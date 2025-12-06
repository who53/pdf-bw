FLAGS = -Wall -O3 -march=native -pthread `pkg-config --libs --cflags poppler-glib cairo gio-2.0`

TARGET = pdf-bw
SRC = main.c

all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) -o $(TARGET) $(SRC) $(FLAGS)

clean:
	rm -f $(TARGET)

.PHONY: all clean
