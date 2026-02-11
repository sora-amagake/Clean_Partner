# 出力ファイル名
TARGET = clean_partner

# ソースコード
SRC = src/main.c

# コンパイラ
CC = gcc

# GTKの設定（pkg-configで自動取得）
CFLAGS = `pkg-config --cflags gtk+-3.0`
LIBS   = `pkg-config --libs gtk+-3.0`

# ビルドルール
$(TARGET): $(SRC)
	$(CC) -g $(SRC) -o $(TARGET) $(CFLAGS) $(LIBS)

# お掃除（不要ファイル削除）
clean:
	rm -f $(TARGET) *.o