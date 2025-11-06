#include<linux/kernel.h>
#include<linux/module.h>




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


int my_module_init(void ){
	alloc_chrdev_region(&dev_num , 0 , 1 , NULL );
	cdev_init();
	cdev_add();


	my_class = class_create() ;
	create_device(my_class , );


}


void my_module_exit(void ){


}

