LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)

# 32 bits (AML32 + MenuSZK) e 64 bits (AML64 + menuSZK_v2) usam o mesmo codigo
ifeq ($(TARGET_ARCH_ABI), armeabi-v7a)
    LOCAL_MODULE := PoliceModSZK
else
    LOCAL_MODULE := PoliceModSZK_64
endif

LOCAL_CPP_EXTENSION := .cpp .cc
LOCAL_CPP_FEATURES += rtti exceptions

rwildcard = $(foreach d,$(wildcard $(1)/*),$(call rwildcard,$(d),$(2)) $(filter $(subst *,%,$(2)),$(d)))

# src/ (recursivo) + aml/mod/ ; caminhos relativos a LOCAL_PATH
LOCAL_SRC_FILES := $(patsubst $(LOCAL_PATH)/%,%,$(call rwildcard,$(LOCAL_PATH)/src,*.cpp) $(wildcard $(LOCAL_PATH)/aml/mod/*.cpp))

# src/menucompat/ adapta o menuSZK_v2 (64 bits); em 32 bits o MenuSZK original e usado direto
ifeq ($(TARGET_ARCH_ABI), armeabi-v7a)
    LOCAL_SRC_FILES := $(filter-out src/menucompat/%,$(LOCAL_SRC_FILES))
endif

LOCAL_C_INCLUDES += $(LOCAL_PATH) $(LOCAL_PATH)/include $(LOCAL_PATH)/aml

LOCAL_CXXFLAGS += -O2 -DNDEBUG -std=c++17
LOCAL_LDLIBS += -llog

include $(BUILD_SHARED_LIBRARY)
