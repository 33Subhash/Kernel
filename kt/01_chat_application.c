#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>
#include <linux/string.h>


#define MAX_SIZE 100 

//struct cdev my_cdev;
struct class_create *my_class ;

char kernel_buff[MAX_SIZE] ;
//char kernel_buff1[MAX_SIZE] ;

static ssize_t my_open( struct inode *inode , struct file *file){


}

static ssize_t my_read(struct file *file , char __user *buff , size_t size , off_t *off_set  ){
	
	int s ;
	if(size < strlen(kernel_buff ) ){
		//sprintf(kernel_buff1 ,"from kernel : %s\n" , kernel_buff );
	     	s=copy_to_user(buff , kernel_buff , strlen(kernel_buff));
		return s;

	}	

}


static ssize_t my_write(struct file *file , char __user *buff , size_t size , off_t *off_set  ){
		
	if(size > MAX_SIZE ){
		return -1
	}

	copy_from_user(kernel_buff , buff , size );
	kernel_buff[size]='\0';
	
	pr_info("from user : %s\n", kernel_buff );
	return size  ;

}

struct cdev_num dev_num ;


struct file_operation fops={

	.open = my_open ,
	.write =my_write ,
	.read =my_read , 


};

struct cdev my_cdev ;

/*

int my_module_init(void ){
	alloc_chrdev_region(&dev_num , 0 , 1 , NULL );
	cdev_init();
	cdev_add();


	my_class = class_create() ;
	create_device(my_class , );


}


*/


/*
void my_module_exit(void ){


}
*/

static struct file_operations my_fops = {
    .owner = THIS_MODULE,
    .open = my_open,
    .read = my_read,
    .write = my_write,
};

static int __init my_module_init(void)
{
    int ret;

    ret = alloc_chrdev_region(&dev_num, 0, 1, "my_driver");
    if (ret < 0)
        return ret;

    cdev_init(&my_cdev, &my_fops);
    cdev_add(&my_cdev, dev_num, 1);

    my_class = class_create( "my_class");
    device_create(my_class, NULL, dev_num, NULL, "my_device");

    pr_info("driver loaded\n");
    return 0;
}

static void __exit my_module_exit(void)
{
    device_destroy(my_class, dev_num);
    class_destroy(my_class);
    cdev_del(&my_cdev);
    unregister_chrdev_region(dev_num, 1);
    pr_info("driver removed\n");
}

module_init(my_module_init);
module_exit(my_module_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Subhash");




