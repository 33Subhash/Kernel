obj-m += 01_chat_application.o

KDIR := /lib/modules/`uname -r`/build

all:
	make -C $(KDIR) M=$(pwd) modules
	
clean:
	make -C $(KDIR) M=$(PWD) clean	
