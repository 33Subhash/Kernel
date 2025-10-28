/*
 * multi-device-char-driver.c
 *
 * Minimal kernel module implementing 3 character devices with different
 * permissions enforced by the driver logic (not relying on node file mode):
 *  - /dev/dev1  : read-only
 *  - /dev/dev2  : write-only
 *  - /dev/dev3  : read-write
 *
 * Each device has its own private data structure (buffer, size, mutex).
 * The driver has a private structure that contains all device privates and
 * other driver-wide state.
 *
 * If a user attempts an operation not permitted by the device, the driver
 * emits debug messages (pr_err/pr_info) and returns appropriate error codes
 * (e.g., -EACCES).
 *
 * Build:
 *   make -C /lib/modules/$(uname -r)/build M=$(PWD) modules
 *
 * Test (on target):
 *   sudo mknod /dev/dev1 c <major> <minor0>
 *   sudo mknod /dev/dev2 c <major> <minor1>
 *   sudo mknod /dev/dev3 c <major> <minor2>
 *   # or allow driver to create device nodes by using class_create/device_create
 */

#include <linux/module.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>
#include <linux/device.h>

#define DRIVER_NAME "multi_dev"
#define DEVICE_COUNT 3
#define DEV_BUFFER_SIZE 1024

/* permission flags for each device (internal representation) */
enum dev_perm {
    DEV_PERM_READ_ONLY = 0,
    DEV_PERM_WRITE_ONLY,
    DEV_PERM_READ_WRITE,
};

struct dev_private {
    char *buffer;            /* data buffer */
    size_t size;             /* valid data length */
    struct mutex lock;       /* protect buffer */
    enum dev_perm perm;      /* permission for this device */
    int minor;               /* minor number */
    struct device *device;   /* device struct for sysfs/dev node */
};

struct driver_private {
    dev_t devt;
    struct cdev cdev;
    struct class *class;
    struct dev_private *deves; /* array of device privates */
};

static struct driver_private *drv;

/* device names shown in /dev */
static const char *dev_names[DEVICE_COUNT] = { "dev1", "dev2", "dev3" };

/* helper: check open flags against device permission */
static int check_open_perm(struct dev_private *dp, int flags)
{
    bool wants_read = false, wants_write = false;

    if ((flags & O_ACCMODE) == O_RDONLY)
        wants_read = true;
    else if ((flags & O_ACCMODE) == O_WRONLY)
        wants_write = true;
    else if ((flags & O_ACCMODE) == O_RDWR) {
        wants_read = wants_write = true;
    }

    switch (dp->perm) {
    case DEV_PERM_READ_ONLY:
        if (wants_write) {
            pr_err("%s: open denied: device%d is read-only\n", DRIVER_NAME, dp->minor);
            return -EACCES;
        }
        break;
    case DEV_PERM_WRITE_ONLY:
        if (wants_read) {
            pr_err("%s: open denied: device%d is write-only\n", DRIVER_NAME, dp->minor);
            return -EACCES;
        }
        break;
    case DEV_PERM_READ_WRITE:
        /* always allowed */
        break;
    }
    pr_info("%s: device%d opened (flags=0x%x)\n", DRIVER_NAME, dp->minor, flags);
    return 0;
}

static int multi_open(struct inode *inode, struct file *file)
{
    struct dev_private *dp = container_of(inode->i_cdev, struct driver_private, cdev)->deves;
    int minor = iminor(inode);

    if (minor < 0 || minor >= DEVICE_COUNT) {
        pr_err("%s: invalid minor %d on open\n", DRIVER_NAME, minor);
        return -ENODEV;
    }

    dp = &dp[minor];
    file->private_data = dp;

    return check_open_perm(dp, file->f_flags);
}

static ssize_t multi_read(struct file *file, char __user *buf, size_t count, loff_t *ppos)
{
    struct dev_private *dp = file->private_data;
    ssize_t to_copy, ret = 0;

    if (!dp)
        return -ENODEV;

    /* permission check: if device is write-only, reject read operations */
    if (dp->perm == DEV_PERM_WRITE_ONLY) {
        pr_err("%s: read denied: device%d is write-only\n", DRIVER_NAME, dp->minor);
        return -EACCES;
    }

    if (mutex_lock_interruptible(&dp->lock))
        return -ERESTARTSYS;

    if (*ppos >= dp->size) {
        ret = 0; /* EOF */
        goto out;
    }

    to_copy = min(count, dp->size - (size_t)*ppos);
    if (copy_to_user(buf, dp->buffer + *ppos, to_copy)) {
        ret = -EFAULT;
        goto out;
    }

    *ppos += to_copy;
    ret = to_copy;

out:
    mutex_unlock(&dp->lock);
    pr_info("%s: device%d read %zd bytes\n", DRIVER_NAME, dp->minor, ret);
    return ret;
}

static ssize_t multi_write(struct file *file, const char __user *buf, size_t count, loff_t *ppos)
{
    struct dev_private *dp = file->private_data;
    ssize_t to_store, ret = 0;

    if (!dp)
        return -ENODEV;

    /* permission check: if device is read-only, reject write operations */
    if (dp->perm == DEV_PERM_READ_ONLY) {
        pr_err("%s: write denied: device%d is read-only\n", DRIVER_NAME, dp->minor);
        return -EACCES;
    }

    if (mutex_lock_interruptible(&dp->lock))
        return -ERESTARTSYS;

    /* simple circular-like behavior: cap at buffer size */
    to_store = min(count, (size_t)(DEV_BUFFER_SIZE - *ppos));
    if (to_store <= 0) {
        ret = -ENOSPC;
        goto out;
    }

    if (copy_from_user(dp->buffer + *ppos, buf, to_store)) {
        ret = -EFAULT;
        goto out;
    }

    *ppos += to_store;
    dp->size = max(dp->size, (size_t)*ppos);
    ret = to_store;

out:
    mutex_unlock(&dp->lock);
    pr_info("%s: device%d wrote %zd bytes\n", DRIVER_NAME, dp->minor, ret);
    return ret;
}

static int multi_release(struct inode *inode, struct file *file)
{
    struct dev_private *dp = file->private_data;
    if (dp)
        pr_info("%s: device%d released\n", DRIVER_NAME, dp->minor);
    return 0;
}

static const struct file_operations fops = {
    .owner = THIS_MODULE,
    .open = multi_open,
    .read = multi_read,
    .write = multi_write,
    .release = multi_release,
};

static int __init multi_init(void)
{
    int ret, i;

    drv = kzalloc(sizeof(*drv), GFP_KERNEL);
    if (!drv)
        return -ENOMEM;

    /* allocate a multi-major range */
    ret = alloc_chrdev_region(&drv->devt, 0, DEVICE_COUNT, DRIVER_NAME);
    if (ret) {
        pr_err("%s: alloc_chrdev_region failed: %d\n", DRIVER_NAME, ret);
        goto err_alloc;
    }

    cdev_init(&drv->cdev, &fops);
    drv->cdev.owner = THIS_MODULE;
    ret = cdev_add(&drv->cdev, drv->devt, DEVICE_COUNT);
    if (ret) {
        pr_err("%s: cdev_add failed: %d\n", DRIVER_NAME, ret);
        goto err_cdev;
    }

    drv->class = class_create(THIS_MODULE, DRIVER_NAME);
    if (IS_ERR(drv->class)) {
        pr_err("%s: class_create failed\n", DRIVER_NAME);
        ret = PTR_ERR(drv->class);
        goto err_class;
    }

    drv->deves = kcalloc(DEVICE_COUNT, sizeof(struct dev_private), GFP_KERNEL);
    if (!drv->deves) {
        ret = -ENOMEM;
        goto err_deves;
    }

    /* initialize each device private and create device nodes */
    for (i = 0; i < DEVICE_COUNT; ++i) {
        struct dev_private *dp = &drv->deves[i];
        dp->buffer = kzalloc(DEV_BUFFER_SIZE, GFP_KERNEL);
        if (!dp->buffer) {
            ret = -ENOMEM;
            goto err_device_alloc;
        }
        dp->size = 0;
        mutex_init(&dp->lock);
        dp->minor = i;

        /* set permissions: 0->read-only, 1->write-only, 2->read-write */
        if (i == 0) dp->perm = DEV_PERM_READ_ONLY;
        else if (i == 1) dp->perm = DEV_PERM_WRITE_ONLY;
        else dp->perm = DEV_PERM_READ_WRITE;

        /* create device node /dev/devX */
        dp->device = device_create(drv->class, NULL, MKDEV(MAJOR(drv->devt), i), dp, "%s", dev_names[i]);
        if (IS_ERR(dp->device)) {
            pr_err("%s: device_create failed for %s\n", DRIVER_NAME, dev_names[i]);
            ret = PTR_ERR(dp->device);
            goto err_device_alloc;
        }

        /* Note: device_create does not allow specifying device node permissions portably
         * across kernel versions; driver enforces permissions itself in open/read/write.
         */

        pr_info("%s: created /dev/%s (major=%d minor=%d)\n", DRIVER_NAME, dev_names[i], MAJOR(drv->devt), i);
    }

    pr_info("%s: initialized with major %d\n", DRIVER_NAME, MAJOR(drv->devt));
    return 0;

err_device_alloc:
    while (--i >= 0) {
        device_destroy(drv->class, MKDEV(MAJOR(drv->devt), i));
        kfree(drv->deves[i].buffer);
    }
    kfree(drv->deves);
err_deves:
    class_destroy(drv->class);
err_class:
    cdev_del(&drv->cdev);
err_cdev:
    unregister_chrdev_region(drv->devt, DEVICE_COUNT);
err_alloc:
    kfree(drv);
    return ret;
}

static void __exit multi_exit(void)
{
    int i;
    if (!drv)
        return;

    for (i = 0; i < DEVICE_COUNT; ++i) {
        device_destroy(drv->class, MKDEV(MAJOR(drv->devt), i));
        kfree(drv->deves[i].buffer);
    }
    kfree(drv->deves);
    class_destroy(drv->class);
    cdev_del(&drv->cdev);
    unregister_chrdev_region(drv->devt, DEVICE_COUNT);
    kfree(drv);

    pr_info("%s: unloaded\n", DRIVER_NAME);
}

module_init(multi_init);
module_exit(multi_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Generated for Subhash Swarna");
MODULE_DESCRIPTION("Multi-device char driver with per-device permissions and private data");

