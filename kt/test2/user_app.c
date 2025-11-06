#include<stdio.h>
#include<string.h>
#include<unistd.h>
//#include<fs.h>
#include<fcntl.h>


int main(){
	
	int fd = open( "/dev/my_device", O_RDWR) ;
	char s[100];
	if( fd < 0 ){
		printf("file not exist \n");
		return 0;
	}		

	while(1){
		printf("enter message to send kernel :\n");
		scanf("%s",s);

		write(fd , s , strlen(s));
		memset(s , 0 , strlen(s));

		read(fd , s , sizeof(s));
		
		printf("from kernel : %s\n" , s );

	}
}
