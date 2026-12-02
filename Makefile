CXX = c++
CPPFLAGS += -Iinclude -Ithird_party/cpp-httplib -Ithird_party
CXXFLAGS += -std=c++20 -Wall -Wextra -Wpedantic -pthread

ifeq ($(shell uname -s),Darwin)
# Use the SDK belonging to the selected Apple developer tools.
export SDKROOT ?= $(shell xcrun --sdk macosx --show-sdk-path)
endif

TARGET = build/glove

SOURCES = src/cli/parser.cpp \
          src/codec/glove_json.cpp \
          src/codec/glove_text.cpp \
          src/glove/glove.cpp \
          src/glove/pair.cpp \
          src/main.cpp \
          src/mock.cpp \
          src/nodes/client.cpp \
          src/nodes/primary.cpp \
          src/nodes/secondary.cpp \
          src/sessions/http.cpp \
          src/transport/http/client.cpp \
          src/transport/http/server.cpp \
          src/transport/socket.cpp \
          src/transport/tcp/client.cpp \
          src/transport/tcp/framing.cpp \
          src/transport/tcp/server.cpp \
          src/transport/udp/endpoint.cpp \
          src/transport/udp/envelope.cpp \
          src/transport/udp/receiver.cpp \
          src/transport/udp/sender.cpp

HEADERS = include/cli/configuration.hpp \
          include/cli/parser.hpp \
          include/codec/glove_json.hpp \
          include/codec/glove_text.hpp \
          include/glove/glove.hpp \
          include/glove/pair.hpp \
          include/mock.hpp \
          include/nodes/client.hpp \
          include/nodes/network.hpp \
          include/nodes/node.hpp \
          include/nodes/primary.hpp \
          include/nodes/secondary.hpp \
          include/sessions/http.hpp \
          include/transport/http/client.hpp \
          include/transport/http/server.hpp \
          include/transport/socket.hpp \
          include/transport/tcp/client.hpp \
          include/transport/tcp/framing.hpp \
          include/transport/tcp/server.hpp \
          include/transport/udp/endpoint.hpp \
          include/transport/udp/envelope.hpp \
          include/transport/udp/receiver.hpp \
          include/transport/udp/sender.hpp \
          third_party/nlohmann/json.hpp \
          third_party/cpp-httplib/httplib.h

.DELETE_ON_ERROR:
.DEFAULT_GOAL := all
.PHONY: all clean run test-unit test-integration test

all: $(TARGET) recognition

$(TARGET): $(SOURCES) $(HEADERS) Makefile
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(SOURCES) $(LDFLAGS) $(LDLIBS) -o $@

UNIT_TARGET = build/test-unit
UNIT_SOURCES = tests/unit/cli/test_parser.cpp \
          tests/unit/codec/test_glove_json.cpp \
          tests/unit/codec/test_glove_text.cpp \
          tests/unit/glove/test_glove.cpp \
          tests/unit/glove/test_pair.cpp \
          tests/unit/sessions/test_http.cpp \
          tests/unit/test_main.cpp \
          tests/unit/test_mock.cpp \
          tests/unit/transport/tcp/test_framing.cpp \
          tests/unit/transport/udp/test_envelope.cpp

UNIT_PRODUCTION_SOURCES = $(filter-out src/main.cpp,$(SOURCES))

$(UNIT_TARGET): $(UNIT_SOURCES) tests/unit/test_support.hpp $(UNIT_PRODUCTION_SOURCES) $(HEADERS) Makefile
	mkdir -p build
	$(CXX) $(CPPFLAGS) -Itests/unit $(CXXFLAGS) $(UNIT_SOURCES) $(UNIT_PRODUCTION_SOURCES) $(LDFLAGS) $(LDLIBS) -o $@

test-unit: $(UNIT_TARGET)
	./$(UNIT_TARGET) "$(abspath tests/fixtures)"

TRANSPORT_TEST_TARGET = build/test-transport
TRANSPORT_TEST_SOURCES = tests/integration/transport/transport_driver.cpp \
          src/transport/http/client.cpp \
          src/transport/http/server.cpp \
          src/transport/socket.cpp \
          src/transport/tcp/client.cpp \
          src/transport/tcp/framing.cpp \
          src/transport/tcp/server.cpp \
          src/transport/udp/endpoint.cpp \
          src/transport/udp/envelope.cpp \
          src/transport/udp/receiver.cpp \
          src/transport/udp/sender.cpp

$(TRANSPORT_TEST_TARGET): $(TRANSPORT_TEST_SOURCES) $(HEADERS) Makefile
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(TRANSPORT_TEST_SOURCES) $(LDFLAGS) $(LDLIBS) -o $@

test-integration: $(TARGET) $(TRANSPORT_TEST_TARGET) recognition
	python3 -B -m unittest discover -s tests/integration -t tests -p 'test_*.py' -v

# Ordered recursive recipes keep the suites sequential even with make -j.
test:
	$(MAKE) test-unit
	$(MAKE) test-recognition
	$(MAKE) test-integration

clean:
	rm -f $(TARGET) $(UNIT_TARGET) $(TRANSPORT_TEST_TARGET) \
	$(RECOGNITION_TARGET) $(DETECTOR_TEST_TARGET) $(PROCESSOR_TEST_TARGET)

run: all
	./$(TARGET)

# Chord recognition CLI
RECOGNITION_TARGET = build/chord-detect

RECOGNITION_SOURCES = src/recognition/chord_detect_cli.cpp \
          src/recognition/chord_detector.cpp \
          src/transport/http/client.cpp \
          src/transport/socket.cpp

RECOGNITION_HEADERS = include/recognition/chord_detector.hpp \
          include/recognition/chord_processor.hpp

.PHONY: recognition test-recognition

recognition: $(RECOGNITION_TARGET)

$(RECOGNITION_TARGET): $(RECOGNITION_SOURCES) $(RECOGNITION_HEADERS) $(HEADERS) Makefile
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(RECOGNITION_SOURCES) $(LDFLAGS) $(LDLIBS) -o $@

# Recognition unit tests
DETECTOR_TEST_TARGET = build/test-chord-detector
PROCESSOR_TEST_TARGET = build/test-chord-processor

RECOGNITION_TEST_SOURCES = src/recognition/chord_detector.cpp \
          src/glove/glove.cpp \
          src/glove/pair.cpp \
          src/mock.cpp \
          src/codec/glove_text.cpp

$(DETECTOR_TEST_TARGET): tests/recognition/test_chord_detector.cpp $(RECOGNITION_TEST_SOURCES) $(RECOGNITION_HEADERS) $(HEADERS) Makefile
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/recognition/test_chord_detector.cpp $(RECOGNITION_TEST_SOURCES) $(LDFLAGS) $(LDLIBS) -o $@

$(PROCESSOR_TEST_TARGET): tests/recognition/test_chord_processor.cpp src/recognition/chord_processor.cpp $(RECOGNITION_TEST_SOURCES) $(RECOGNITION_HEADERS) $(HEADERS) Makefile
	mkdir -p build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) tests/recognition/test_chord_processor.cpp src/recognition/chord_processor.cpp $(RECOGNITION_TEST_SOURCES) $(LDFLAGS) $(LDLIBS) -o $@

test-recognition: $(DETECTOR_TEST_TARGET) $(PROCESSOR_TEST_TARGET)
	./$(DETECTOR_TEST_TARGET)
	./$(PROCESSOR_TEST_TARGET)
