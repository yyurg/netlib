NAME ?= netlib
BUILD ?= build
VER ?=

CXX ?= clang++
AR ?= ar

MACRO ?= ENABLE_DEBUG_LOG ENABLE_TIMER_BITMAP
EFLAGS ?= -O0 -march=native -DNDEBUG 

EXT_INCLUDE_DIRS ?= /usr/local/include
EXT_LIB_DIRS ?=
LIBS ?=

CPPFLAGS += -I.
CPPFLAGS += $(addprefix -I,$(EXT_INCLUDE_DIRS))
CPPFLAGS += $(addprefix -D,$(MACRO))

CXXFLAGS += -std=c++20 -fno-rtti -fno-exceptions
CXXFLAGS += -Wall -Wextra -Wwrite-strings -Wno-invalid-offsetof
CXXFLAGS += -Wno-missing-field-initializers
CXXFLAGS += -g -fPIC -pthread
CXXFLAGS += $(EFLAGS)

LDFLAGS += -pthread
LDFLAGS += $(addprefix -L,$(EXT_LIB_DIRS))
LDFLAGS += $(foreach dir,$(EXT_LIB_DIRS),-Wl,-rpath=$(dir))

LDLIBS += $(addprefix -l,$(LIBS))

ifeq ($(strip $(VER)),)
SNAME := lib$(NAME).a
DNAME := lib$(NAME).so
else
SNAME := lib$(NAME).a.$(VER)
DNAME := lib$(NAME).so.$(VER)
endif

SRC := $(filter-out main.cpp,$(wildcard *.cpp))
OBJ := $(patsubst %.cpp,$(BUILD)/obj/%.o,$(SRC))
DEP := $(OBJ:.o=.d)

STATIC_LIB := $(BUILD)/lib/$(SNAME)
DYNAMIC_LIB := $(BUILD)/lib/$(DNAME)

.PHONY: all static dynamic main test_stl test_timer clean

all: static dynamic

static: $(STATIC_LIB)

dynamic: $(DYNAMIC_LIB)
	mkdir -p $(BUILD)/include
	cp netlib.h $(BUILD)/include/$(NAME).h

$(BUILD)/obj/%.o: %.cpp
	mkdir -p $(dir $@)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(STATIC_LIB): $(OBJ)
	mkdir -p $(dir $@)
	$(AR) rcs $@ $^

$(DYNAMIC_LIB): $(OBJ)
	mkdir -p $(dir $@)
	$(CXX) -shared $(LDFLAGS) $^ $(LDLIBS) -o $@

main: $(STATIC_LIB) main.cpp
	mkdir -p $(BUILD)/bin
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) \
		main.cpp $(STATIC_LIB) $(LDFLAGS) $(LDLIBS) \
		-o $(BUILD)/bin/$(NAME).out

test_stl: $(STATIC_LIB) test/test_stl.cpp
	mkdir -p $(BUILD)/bin
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) \
		test/test_stl.cpp $(STATIC_LIB) $(LDFLAGS) $(LDLIBS) \
		-o $(BUILD)/bin/test_stl.out

test_timer: $(STATIC_LIB) test/test_timer.cpp
	mkdir -p $(BUILD)/bin
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) \
		test/test_timer.cpp $(STATIC_LIB) $(LDFLAGS) $(LDLIBS) \
		-o $(BUILD)/bin/test_timer.out

clean:
	rm -rf $(BUILD)

-include $(DEP)