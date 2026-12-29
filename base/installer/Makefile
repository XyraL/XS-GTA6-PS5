# The installer for scripts, built with the PS5 payload SDK like the loader. Run it through `make installer`.

PS5_PAYLOAD_SDK ?= /opt/ps5-payload-sdk
include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk

SRC      := $(wildcard base/installer/*.cpp) base/loader/src/files.cpp
CXXFLAGS := -std=c++20 -fno-exceptions -fno-rtti -Wall -Wextra -Wno-missing-field-initializers -Werror -O2 \
            -Ibase/loader/include -I$(GENERATED) -ffile-prefix-map=$(CURDIR)/= -Wl,--strip-debug

$(OUT): $(SRC) base/installer/pack.hpp base/loader/include/ol_loader/files.hpp $(GENERATED)/ol_version.hpp
	@echo '  CXX   $@'
	@$(CXX) $(CXXFLAGS) -o $@ $(SRC)
