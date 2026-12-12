default: runtests

BUILD=testbuild
.PHONY: runtests clean

CC=clang
CXX=clang++

INCLUDE=-I external/googletest/googletest \
	-I external/googletest/googletest/include \
	-I external/googletest/googlemock/include \
	-I src \
	-I ../deadbeef/include

CFLAGS=-O2 -gdwarf $(INCLUDE) \
	-D_GNU_SOURCE \
	-DXCTEST \
	-DGOOGLETEST_STATIC

LIBRARIES=-lsqlite3 -lpthread -lm

TEST_C_SOURCES=src/cache.c src/config.c src/ruler_scale.c src/utils.c src/waveform_core.c src/waveform_render_data.c Tests/ddb_stub.c
TEST_C_OBJS:=$(addprefix $(BUILD)/,\
	$(notdir $(patsubst %.c,%.o,$(TEST_C_SOURCES))) \
)

ifdef DDB_TEST_SUITES
	TEST_CPP_SOURCES=$(addprefix Tests/,$(addsuffix Tests.cpp,$(DDB_TEST_SUITES)))
else
	TEST_CPP_SOURCES=$(wildcard Tests/*Tests.cpp)
endif
TEST_CPP_SOURCES:=Tests/gtest-runner.cpp $(TEST_CPP_SOURCES)
TEST_CPP_OBJS:=$(addprefix $(BUILD)/,\
	$(notdir $(patsubst %.cpp,%.o,$(TEST_CPP_SOURCES))) \
)

GOOGLE_TEST_SOURCES=external/googletest/googletest/src/gtest-all.cc
GOOGLE_TEST_OBJS:=$(addprefix $(BUILD)/,$(notdir $(patsubst %.cc,%.o,$(GOOGLE_TEST_SOURCES))))

VPATH=src \
	external/googletest/googletest/src \
	Tests

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%.o: %.c | $(BUILD)
	$(CC) -std=c99 $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: %.cpp | $(BUILD)
	$(CXX) -std=c++17 $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: %.cc | $(BUILD)
	$(CXX) -std=c++17 $(CFLAGS) -c $< -o $@

$(BUILD)/runtests: $(TEST_C_OBJS) $(GOOGLE_TEST_OBJS) $(TEST_CPP_OBJS)
	$(CXX) $(LDFLAGS) $(TEST_C_OBJS) $(GOOGLE_TEST_OBJS) $(TEST_CPP_OBJS) $(LIBRARIES) -o $@

runtests: $(BUILD)/runtests
	cd $(BUILD) ; ./runtests

$(BUILD)/Test%: $(TEST_C_OBJS) $(GOOGLE_TEST_OBJS) $(BUILD)/%Tests.o $(BUILD)/gtest-runner.o
	$(CXX) $(LDFLAGS) $^ $(LIBRARIES) -o $@

Test%: $(BUILD)/Test%
	$<

clean:
	rm -rf $(BUILD)
