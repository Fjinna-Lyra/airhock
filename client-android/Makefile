# Manual Android build (no Gradle).
#
# The Android SDK/NDK and the tools below are expected on this machine.
# Override any path or the baked-in server address from the command line:
#
#   make SERVER_IP=192.168.1.50 SERVER_PORT=5000
#   make ANDROID_SDK=/opt/android-sdk ANDROID_NDK=/path/to/ndk
#
# Output: airhockey.apk

ANDROID_SDK         ?= /opt/android-sdk
ANDROID_NDK         ?= $(ANDROID_SDK)/ndk/27.0.12077973
ANDROID_BUILD_TOOLS ?= $(ANDROID_SDK)/build-tools/37.0.0
ANDROID_PLATFORM    ?= $(ANDROID_SDK)/platforms/android-36/android.jar

TOOLCHAIN := $(ANDROID_NDK)/toolchains/llvm/prebuilt/linux-x86_64
API       ?= 29
TARGET_SDK ?= 34

AAPT2     := $(ANDROID_BUILD_TOOLS)/aapt2
ZIPALIGN  := $(ANDROID_BUILD_TOOLS)/zipalign
APKSIGNER := $(ANDROID_BUILD_TOOLS)/apksigner

CC_ARM64  := $(TOOLCHAIN)/bin/aarch64-linux-android$(API)-clang
CC_X86_64 := $(TOOLCHAIN)/bin/x86_64-linux-android$(API)-clang

APP_NAME := airhockey
PACKAGE  := com.example.airhockey
APK      := $(APP_NAME).apk
ACTIVITY := android.app.NativeActivity

SERVER_IP   ?= 10.76.241.47
SERVER_PORT ?= 5000

CONFIG_HEADER := build/ah_config.h

CFLAGS := -std=c11 -O2 -Wall -Wextra -Wpedantic \
          -Iinclude -Ibuild -Ithird_party/raylib/include \
          -DPLATFORM_ANDROID -DANDROID \
          -fPIC -MMD -MP

LDFLAGS := -shared \
           -Wl,--undefined=ANativeActivity_onCreate \
           -Wl,--wrap=fopen \
           -Wl,--no-undefined \
           -Wl,-z,noexecstack -Wl,-z,relro -Wl,-z,now \
           -Wl,--build-id
LDLIBS := -lraylib -lm -ldl -llog -landroid -lEGL -lGLESv2

SRCS := src/main.c src/net.c src/render.c

ARM64_OBJS  := $(patsubst src/%.c,build/arm64-v8a/%.o,$(SRCS))
X86_64_OBJS := $(patsubst src/%.c,build/x86_64/%.o,$(SRCS))

ARM64_LIB  := build/arm64-v8a/lib$(APP_NAME).so
X86_64_LIB := build/x86_64/lib$(APP_NAME).so

KEYSTORE  := debug.keystore
KEY_ALIAS := androiddebugkey
KEY_PASS  := android
KEY_DNAME := CN=Air Hockey,O=Local,C=US

.PHONY: all apk install run uninstall clean FORCE

all: $(APK)

# Regenerate only when the address actually changes, so ordinary builds stay
# incremental but `make SERVER_IP=...` reliably rebuilds everything.
$(CONFIG_HEADER): FORCE
	@mkdir -p $(dir $@)
	@printf '#ifndef AH_ANDROID_CONFIG_H\n#define AH_ANDROID_CONFIG_H\n#define AH_DEFAULT_SERVER "%s"\n#define AH_DEFAULT_PORT %s\n#endif\n' \
	    "$(SERVER_IP)" "$(SERVER_PORT)" > $@.tmp
	@if cmp -s $@.tmp $@; then rm -f $@.tmp; else mv $@.tmp $@; \
	    echo "server: $(SERVER_IP):$(SERVER_PORT)"; fi

FORCE:

build/arm64-v8a/%.o: src/%.c $(CONFIG_HEADER)
	@mkdir -p $(dir $@)
	$(CC_ARM64) $(CFLAGS) -c $< -o $@

build/x86_64/%.o: src/%.c $(CONFIG_HEADER)
	@mkdir -p $(dir $@)
	$(CC_X86_64) $(CFLAGS) -c $< -o $@

$(ARM64_LIB): $(ARM64_OBJS) third_party/raylib/lib/arm64-v8a/libraylib.a
	$(CC_ARM64) -o $@ $(ARM64_OBJS) $(LDFLAGS) \
	    -Lthird_party/raylib/lib/arm64-v8a $(LDLIBS)

$(X86_64_LIB): $(X86_64_OBJS) third_party/raylib/lib/x86_64/libraylib.a
	$(CC_X86_64) -o $@ $(X86_64_OBJS) $(LDFLAGS) \
	    -Lthird_party/raylib/lib/x86_64 $(LDLIBS)

$(KEYSTORE):
	keytool -genkeypair -keystore $@ -storepass $(KEY_PASS) \
	    -keypass $(KEY_PASS) -alias $(KEY_ALIAS) -keyalg RSA -keysize 2048 \
	    -validity 10000 -dname "$(KEY_DNAME)"

build/app-unsigned.apk: AndroidManifest.xml $(ARM64_LIB) $(X86_64_LIB)
	@mkdir -p build/apk/lib/arm64-v8a build/apk/lib/x86_64
	$(AAPT2) link -o $@ -I $(ANDROID_PLATFORM) --manifest AndroidManifest.xml \
	    --min-sdk-version $(API) --target-sdk-version $(TARGET_SDK)
	cp $(ARM64_LIB) build/apk/lib/arm64-v8a/
	cp $(X86_64_LIB) build/apk/lib/x86_64/
	cd build/apk && zip -q -r ../app-unsigned.apk lib

build/app-aligned.apk: build/app-unsigned.apk
	$(ZIPALIGN) -f -p 4 $< $@

$(APK): build/app-aligned.apk $(KEYSTORE)
	$(APKSIGNER) sign --ks $(KEYSTORE) --ks-key-alias $(KEY_ALIAS) \
	    --ks-pass pass:$(KEY_PASS) --key-pass pass:$(KEY_PASS) \
	    --v2-signing-enabled true --v3-signing-enabled true \
	    --v4-signing-enabled false --out $@ $<
	@echo "Built $@"

apk: $(APK)

install: $(APK)
	adb install -r $(APK)

run: install
	adb shell am start -n $(PACKAGE)/$(ACTIVITY)

uninstall:
	adb uninstall $(PACKAGE) || true

clean:
	rm -rf build $(APK) $(APK).idsig

-include $(wildcard build/*/*.d)
