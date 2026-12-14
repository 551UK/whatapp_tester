TARGET := iphone:clang:latest:14.0
ARCHS = arm64
INSTALL_TARGET_PROCESSES = WhatsApp WhatsAppSMB
# Empty package scheme selects traditional rootful packaging.
THEOS_PACKAGE_SCHEME :=

include $(THEOS)/makefiles/common.mk

TWEAK_NAME = WAOSVersion_tester
WAOSVersion_tester_LOGOS_DEFAULT_GENERATOR = internal
WAOSVersion_tester_FILES = Tweak.x JailedHook.m
WAOSVersion_tester_CFLAGS = -fobjc-arc
WAOSVersion_tester_FRAMEWORKS = UIKit Foundation CoreFoundation

include $(THEOS_MAKE_PATH)/tweak.mk
