TARGET := iphone:clang:latest:15.0
THEOS_PACKAGE_SCHEME := rootless
ARCHS = arm64
INSTALL_TARGET_PROCESSES = WhatsApp
include $(THEOS)/makefiles/common.mk
TWEAK_NAME = WAMigrationCompat
WAMigrationCompat_FILES = Tweak.m
WAMigrationCompat_CFLAGS = -fobjc-arc
WAMigrationCompat_FRAMEWORKS = Foundation UIKit QuartzCore
include $(THEOS_MAKE_PATH)/tweak.mk
