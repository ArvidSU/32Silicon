# QuickTime file check: AVFoundation opens movies the stand-in wrote.
#   make -f tests/unit/qt.mk qt-check
QT_OUT ?= build/tests
QT_CC ?= clang

$(QT_OUT)/qt_file_avfoundation: tests/unit/qt_file_avfoundation.m tests/unit/qt.mk
	@mkdir -p $(QT_OUT)
	$(QT_CC) -fobjc-arc -O2 -Wall -Wextra -Werror -Wno-deprecated-declarations tests/unit/qt_file_avfoundation.m \
		-framework AVFoundation -framework CoreMedia -framework Foundation -o $@

qt-check: $(QT_OUT)/qt_file_avfoundation
	$(QT_OUT)/qt_file_avfoundation build/arm64/32silicon build/guest/qt_movie_fixture.classic

.PHONY: qt-check
