# SPDX-License-Identifier: GPL-2.0
#
# The sensor drivers in this directory, one module per sensor_*.c. The
# framework headers are copied into include/ by the firmware's
# sigmastar-sensor-headers package before the build; cam_os_wrapper.h comes
# from the kernel tree named by KSRC.

ifneq ($(KERNELRELEASE),)
# kbuild leaves sensor_*.mod.c beside the sources; they are not drivers.
obj-m := $(patsubst %.c,%.o,$(filter-out %.mod.c,$(notdir $(wildcard $(src)/sensor_*.c))))
ccflags-y := -I$(src)/include -I$(KSRC)/drivers/sstar/include
else
modules modules_install clean:
	$(MAKE) -C $(KSRC) M=$(CURDIR) $@
endif
