obj-m := 01_char_driver_for_multiple_device.o

# Path to BeagleBone Linux kernel source
KERNEL_DIR := /home/subhash/Workspace/beagleboneblack/linux

# Cross-compiler prefix
CROSS_COMPILE := arm-linux-gnueabihf-

# Architecture
ARCH := arm

# Current directory
PWD := $(shell pwd)

# Default target: build the module
all:
	$(MAKE) -C $(KERNEL_DIR) M=$(PWD) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) modules

# Clean build artifacts
clean:
	$(MAKE) -C $(KERNEL_DIR) M=$(PWD) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) clean
