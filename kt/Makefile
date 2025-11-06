obj-m += 01_chat_application.c

KDIR := /lib/modules/`uname -r`/build

all:
	make -C $(KDIR) M=$(pwd) modules
	
clean:
	make -C $(KDIR) M=$(PWD) clean	
