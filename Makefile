CXX      := g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -Wno-missing-field-initializers -municode -mwindows
LDFLAGS  := -lgdiplus -luser32 -lgdi32 -lcomdlg32 -lcomctl32
SOURCES  := src/main.cpp src/ui.cpp src/render.cpp src/dpi.cpp src/bible_data.cpp src/sqlite_reader.cpp src/settings.cpp
TARGET   := 中文圣经投影.exe

all: $(TARGET)

$(TARGET): $(SOURCES) src/*.h
	$(CXX) $(CXXFLAGS) $(SOURCES) -o $(TARGET) $(LDFLAGS)

clean:
	rm -f $(TARGET)

.PHONY: all clean
