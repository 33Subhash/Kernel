#include <linux/module.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>

#define DRIVER_NAME "multi_dev"
#define DEVICE_COUNT 3
#define DEV_BUFFER_SIZE 1024

/* permission flags */
#define RDONLY   0x1
#define WRONLY   0x10
#define RDWR     0x11

/* per-device private data */
struct pcdev_private_data {
    char *buffer;
    unsigned int size;
    int perm;
    struct cdev cdev;
    struct mutex lock;
};

/* driver-level private data */
struct pcdrv_private_data {
    int total_devices;
    dev_t device_number;
    struct class *class_pcd;
    struct device *device_pcd[DEVICE_COUNT];
    struct pcdev_private_data pcdev_data[DEVICE_COUNT];
};

struct pcdrv_private_data pcdrv_data;

/* ------------ Permission Helper Function ------------ */
static int check_permission(int dev_perm, int access_mode)
{
    if (dev_perm == RDWR)
        return 0;
    if ((dev_perm == RDONLY) && (access_mode & FMODE_WRITE))
        return -EPERM;
    if ((dev_perm == WRONLY) && (access_mode & FMODE_READ))
        return -EPERM;
    return 0;
}

/* ------------ File Operations ------------ */
static int pcd_open(struct inode *inode, struct file *filp)
{
    int ret;
    int minor_n;
    struct pcdev_private_data *dev_data;

    minor_n = MINOR(inode->i_rdev);
    dev_data = container_of(inode->i_cdev, struct pcdev_private_data, cdev);
    filp->private_data = dev_data;

    ret = check_permission(dev_data->perm, filp->f_mode);
    if (ret)
        pr_info("Permission denied for this device\n");
    else
        pr_info("Opened device with minor %d\n", minor_n);

    return ret;
}

static int pcd_release(struct inode *inode, struct file *filp)
{
    pr_info("Device released\n");
    return 0;
}

static ssize_t pcd_read(struct file *filp, char __user *buff, size_t count, loff_t *f_pos)
{
    struct pcdev_private_data *dev_data = filp->private_data;
    ssize_t nbytes;

    if (*f_pos >= dev_data->size)
        return 0; // EOF

    if ((*f_pos + count) > dev_data->size)
        count = dev_data->size - *f_pos;

    if (mutex_lock_interruptible(&dev_data->lock))
        return -ERESTARTSYS;

    if (copy_to_user(buff, dev_data->buffer + *f_pos, count)) {
        mutex_unlock(&dev_data->lock);
        return -EFAULT;
    }

    *f_pos += count;
    nbytes = count;

    mutex_unlock(&dev_data->lock);
    pr_info("Read %zu bytes\n", nbytes);
    return nbytes;
}

static ssize_t pcd_write(struct file *filp, const char __user *buff, size_t count, loff_t *f_pos)
{
    struct pcdev_private_data *dev_data = filp->private_data;
    ssize_t nbytes;

    if ((*f_pos + count) > DEV_BUFFER_SIZE)
        count = DEV_BUFFER_SIZE - *f_pos;

    if (!count)
        return -ENOMEM;

    if (mutex_lock_interruptible(&dev_data->lock))
        return -ERESTARTSYS;

    if (copy_from_user(dev_data->buffer + *f_pos, buff, count)) {
        mutex_unlock(&dev_data->lock);
        return -EFAULT;
    }

    *f_pos += count;
    dev_data->size = *f_pos;
    nbytes = count;

    mutex_unlock(&dev_data->lock);
    pr_info("Written %zu bytes\n", nbytes);
    return nbytes;
}

/* file operations structure */
static struct file_operations pcd_fops = {
    .open = pcd_open,
    .release = pcd_release,
    .read = pcd_read,
    .write = pcd_write,
    .owner = THIS_MODULE,
};

/* ------------ Module Init & Exit ------------ */
static int __init pcd_driver_init(void)
{
    int ret, i;

    /* Allocate device number range */
    ret = alloc_chrdev_region(&pcdrv_data.device_number, 0, DEVICE_COUNT, DRIVER_NAME);
    if (ret < 0) {
        pr_err("Failed to allocate device numbers\n");
        return ret;
    }

    pcdrv_data.class_pcd = class_create(THIS_MODULE ,  DRIVER_NAME);
    if (IS_ERR(pcdrv_data.class_pcd)) {
        pr_err("Class creation failed\n");
        unregister_chrdev_region(pcdrv_data.device_number, DEVICE_COUNT);
        return PTR_ERR(pcdrv_data.class_pcd);
    }

    for (i = 0; i < DEVICE_COUNT; i++) {
        struct pcdev_private_data *dev_data = &pcdrv_data.pcdev_data[i];

        dev_data->buffer = kzalloc(DEV_BUFFER_SIZE, GFP_KERNEL);
        if (!dev_data->buffer) {
            pr_err("Failed to allocate buffer for device %d\n", i);
            ret = -ENOMEM;
            goto err;
        }

        mutex_init(&dev_data->lock);
        dev_data->size = DEV_BUFFER_SIZE;

        /* Set different permissions for each device */
        dev_data->perm = (i == 0) ? RDONLY :
                         (i == 1) ? WRONLY :
                         RDWR;

        cdev_init(&dev_data->cdev, &pcd_fops);
        dev_data->cdev.owner = THIS_MODULE;

        ret = cdev_add(&dev_data->cdev, pcdrv_data.device_number + i, 1);
        if (ret < 0) {
            pr_err("cdev_add failed for device %d\n", i);
            kfree(dev_data->buffer);
            goto err;
        }

        pcdrv_data.device_pcd[i] = device_create(pcdrv_data.class_pcd, NULL,
                                                 pcdrv_data.device_number + i,
                                                 NULL, "pcdev%d", i);
        if (IS_ERR(pcdrv_data.device_pcd[i])) {
            pr_err("Device create failed for device %d\n", i);
            cdev_del(&dev_data->cdev);
            kfree(dev_data->buffer);
            ret = PTR_ERR(pcdrv_data.device_pcd[i]);
            goto err;
        }
    }

    pcdrv_data.total_devices = DEVICE_COUNT;
    pr_info("Multi-device driver loaded successfully\n");
    return 0;

err:
    for (--i; i >= 0; i--) {
        device_destroy(pcdrv_data.class_pcd, pcdrv_data.device_number + i);
        cdev_del(&pcdrv_data.pcdev_data[i].cdev);
        kfree(pcdrv_data.pcdev_data[i].buffer);
    }
    class_destroy(pcdrv_data.class_pcd);
    unregister_chrdev_region(pcdrv_data.device_number, DEVICE_COUNT);
    return ret;
}

static void __exit pcd_driver_exit(void)
{
    int i;

    for (i = 0; i < DEVICE_COUNT; i++) {
        device_destroy(pcdrv_data.class_pcd, pcdrv_data.device_number + i);
        cdev_del(&pcdrv_data.pcdev_data[i].cdev);
        kfree(pcdrv_data.pcdev_data[i].buffer);
    }

    class_destroy(pcdrv_data.class_pcd);
    unregister_chrdev_region(pcdrv_data.device_number, DEVICE_COUNT);
    pr_info("Multi-device driver unloaded\n");
}

module_init(pcd_driver_init);
module_exit(pcd_driver_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Subhash Swarna");
MODULE_DESCRIPTION("Multi-device char driver with per-device permissions");

