obj-$(CONFIG_U8500_MMIO) := st_mmio.o st_mmio_common.o st_mmio_raw.o st_mmio_yuv.o \
			    sensor_sysfs_init.o \
                            htccallback_sysfs_init.o \
			    camera_sysfs_init.o \
			    ar0260_sysfs_init.o
ifeq ($(CONFIG_MACH_CSNDUG),y)
obj-$(CONFIG_U8500_MMIO) += htc_cal_csn.o
else
obj-$(CONFIG_U8500_MMIO) += htc_cal.o
endif
