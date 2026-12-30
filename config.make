APPNAME = LaserDeck
PROJECT_EXTERNAL_SOURCE_PATHS = libs/rtmidi
PROJECT_EXCLUSIONS = $(PROJECT_ROOT)/tests%
ifeq ($(shell uname -s),Darwin)
	PROJECT_DEFINES = __MACOSX_CORE__
	PROJECT_LDFLAGS = -framework CoreMIDI -framework CoreAudio -framework CoreFoundation
	export MAC_OS_MIN_VERSION = 11.0
	export MAC_OS_CPP_VER = -std=c++17
else ifneq (,$(findstring _NT,$(shell uname -s)))
	PROJECT_DEFINES = __WINDOWS_MM__
	PROJECT_LDFLAGS = -mwindows
else
	PROJECT_LDFLAGS = -ljack -lasound
endif
