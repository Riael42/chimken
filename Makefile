CC = gcc
CFLAGS = -Wall -Wextra -O2 -I../raylib/src
LDFLAGS = ../raylib/src/libraylib.a -lm

SRC = main.c
TARGET = crowdemo

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

clean:
	rm -f $(TARGET) *.o

# WebAssembly target (not built by default):
# emcc main.c -o crowdemo.html \
#   -I../raylib/src \
#   -s USE_GLFW=3 \
#   -s ASYNCIFY \
#   -s EXPORTED_RUNTIME_METHODS=['ccall','cwrap'] \
#   --preload-file ../src/Crowdemo/crowbro.png \
#   --preload-file ../src/Crowdemo/crowbroflying.png \
#   -DPLATFORM_WEB
