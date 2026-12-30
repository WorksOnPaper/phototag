MODULE_NAME = phototag
MODULE_OBJS = $(addprefix $(BUILD_DIR)/, phototag.o tagscan.o tagphoto.o \
    tagmodel.o tagnet.o cr2pic.o xmp.o tagalias.o tagbox.o taglog.o)
MODULE_CFLAGS += -O2 -marm -mtune=arm946e-s -Wno-inline
ifdef PHOTOTAG_VERSION
MODULE_CFLAGS += -DPHOTOTAG_VERSION=\"$(PHOTOTAG_VERSION)\"
endif
TOP_DIR = ../..
include $(TOP_DIR)/modules/Makefile
.DEFAULT_GOAL := $(BUILD_DIR)/module_complete
