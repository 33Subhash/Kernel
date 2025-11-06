#include<linux/module.h>
#include<linux/kernel.h>
#include <linux/module.h>
#include <linux/init.h>
#include <linux/fs.h>
#include <linux/cdev.h>
#include <linux/device.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/mutex.h>
#include<linux/string.h>


#define MAX_SIZE 100 

int kernel_buffer[MAX_SIZE] ;
int int_size ;
char kernel_string[MAX_SIZE];


dev_t dev_num;
struct cdev my_cdev  ;


struct class my_class ;



static int my_open(struct inode *inode , struct file *file){
  pr_info("driver opened\n");
  return 0;
}

static ssize_t my_read(struct file *file , char *__user buff, size_t size  , off_t *off ){

    int max=kernel_buffer[0] , min=kernel_buffer[0] ;
    int i;
    
    for(i=0 ; i<int_size ; i++){
      if(max < kernel_buffer[i]){
        max=kernel_buffer[i];
      }
      
      if(min > kernel_buffer[i]){
        min=kernel_buffer[i];
        
      }
    }
    
    snprintf(kernel_string , sizeof(kernel_buffer) , "max  : %d  , min  :%d \n", max  , min );
    
    copy_to_user(buff  , kernel_string , strlen(kernel_string) );
    
    return 0;

}


static ssize_t my_write(struct file *file , char *__user buff, size_t size  , off_t *off ){
  int_size = size/4 ;
  
  if( int_size > MAX_SIZE || (*off) > MAX_SIZE ) {
    return -1;
  }
  
  copy_from_user(kernel_buffer , buff , size ) ;
  return 0;
  
}


struct file_operations  my_fops={

.open =my_open ,
.read =my_read ,
.write=my_write ,

};



int my_module(void ){
        int ret ;

        ret=alloc_chrdev_region(&dev_num , 0 , 1 , "my_driver");

        cdev_init(&my_cdev , &my_fops) ;
        cdev_add(&my_cdev , dev_num , 1);

        my_class=class_create("my_class" );
        device_create(&my_class , NULL , dev_num) ;

        return 0 ;
}

void  my_exit(void){

    class_destroy(&my_class);
    //cdev_unregister(&my_cdev);
    //dealloc_chrdev_region(&dev

}



module_init(my_module);
module_exit(my_exit);



