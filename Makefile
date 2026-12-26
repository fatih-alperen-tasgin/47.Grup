# =============================================================================
# 2026-2027 Güz İşletim Sistemleri Dersi Dönem Projesi - Makefile
# Çoklu İş Parçacıklı Üretici-Tüketici ve Kilitlenme (Deadlock) Tespit Sistemi
# =============================================================================

# Derleyici ve derleme bayrakları (Saf C11 + POSIX pthread, tüm uyarılar açık)
CC       := gcc
CFLAGS   := -Wall -Wextra -std=c11 -D_POSIX_C_SOURCE=200809L -O2 -pthread -Isrc/common -Isrc
LDFLAGS  := -pthread

# Hata ayıklama modu için: make DEBUG=1
ifdef DEBUG
CFLAGS   := -Wall -Wextra -std=c11 -D_POSIX_C_SOURCE=200809L -g -O0 -pthread -Isrc/common -Isrc
endif

# Çıktı çalıştırılabilir dosya adı (.gitignore içindeki *.out kuralıyla uyumlu)
TARGET   := uretici_tuketici.out

# Kaynak dosyaları, başlık dosyaları ve nesne dosyaları
SRCS     := src/main.c \
            src/producer.c \
            src/consumer.c \
            src/deadlock.c \
            src/common/utils.c

HEADERS  := src/common/utils.h
OBJS     := $(SRCS:.c=.o)

# Birim test hedefleri (harici paket gerektirmez)
TEST_TARGET := unit_tests.out
TEST_SRCS   := tests/unit_tests.c \
               src/common/utils.c \
               src/deadlock.c
TEST_OBJS   := $(TEST_SRCS:.c=.o)

# Deney yapılandırma dosyaları ve çıktı dizini
CFG_DIR  := configs
LOG_DIR  := logs

CFG_D1   := $(CFG_DIR)/deney1_dusuk_yuk.cfg
CFG_D2   := $(CFG_DIR)/deney2_yuksek_yuk.cfg
CFG_D3   := $(CFG_DIR)/deney3_kilitlenme.cfg
CFG_D4   := $(CFG_DIR)/deney4_darbogaz.cfg
CFG_D5   := $(CFG_DIR)/deney5_dongusel_bagimlilik.cfg

# Ek deney: kilitlenmeden kurtarma (kilitlenme sıklığını ölçmek için)
CFG_D3B  := $(CFG_DIR)/deney3b_kurtarma.cfg

# Varsayılan hedef: projeyi derler
.PHONY: all test clean clean-logs distclean deney1 deney2 deney3 deney3b deney4 deney5 deneyler grafikler yardim

all: $(TARGET)

# Nesne dosyalarını bağlayarak çalıştırılabilir dosyayı oluşturur
$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $(TARGET) $(LDFLAGS)

# Her bir .c dosyasını karşılık gelen .o nesne dosyasına derler
%.o: %.c $(HEADERS)
	$(CC) $(CFLAGS) -c $< -o $@

# Birim test ikilisini derler ve çalıştırır
$(TEST_TARGET): $(TEST_OBJS)
	$(CC) $(TEST_OBJS) -o $(TEST_TARGET) $(LDFLAGS)

test: $(TEST_TARGET)
	./$(TEST_TARGET)

# Log dizininin var olduğundan emin olur
$(LOG_DIR):
	mkdir -p $(LOG_DIR)

# 5 deney için tekil çalıştırma hedefleri (her biri 60 saniye sürer)
deney1: $(TARGET) | $(LOG_DIR)
	./$(TARGET) $(CFG_D1)

deney2: $(TARGET) | $(LOG_DIR)
	./$(TARGET) $(CFG_D2)

deney3: $(TARGET) | $(LOG_DIR)
	./$(TARGET) $(CFG_D3)

deney3b: $(TARGET) | $(LOG_DIR)
	./$(TARGET) $(CFG_D3B)

deney4: $(TARGET) | $(LOG_DIR)
	./$(TARGET) $(CFG_D4)

deney5: $(TARGET) | $(LOG_DIR)
	./$(TARGET) $(CFG_D5)

# Tüm deneyleri sırayla çalıştırır
deneyler: deney1 deney2 deney3 deney4 deney5

# CSV çıktılarından docs/grafikler altındaki grafikleri üretir (Python 3 + matplotlib)
grafikler:
	python3 araclar/grafik_ciz.py

# Derleme çıktılarını (.o ve çalıştırılabilir dosya) temizler
clean:
	rm -f $(OBJS) tests/unit_tests.o $(TARGET) $(TEST_TARGET)

# Üretilen log ve CSV çıktılarını temizler
clean-logs:
	rm -f $(LOG_DIR)/*.log $(LOG_DIR)/*.csv

# Hem derleme çıktılarını hem de log/CSV dosyalarını temizler
distclean: clean clean-logs

# Kullanılabilir hedefleri listeler
yardim:
	@echo "Kullanım:"
	@echo "  make              : Projeyi derler ($(TARGET))"
	@echo "  make DEBUG=1      : Hata ayıklama sembolleriyle derler (-g -O0)"
	@echo "  make test         : Saf C11 birim testlerini derler ve çalıştırır"
	@echo "  make deney1..5    : İlgili deneyi çalıştırır"
	@echo "  make deney3b      : Ek deney: kilitlenmeden kurtarma ve kilitlenme sıklığı"
	@echo "  make grafikler    : CSV çıktılarından grafikleri üretir (Python 3 + matplotlib)"
	@echo "  make deneyler     : 5 deneyin tamamını sırayla çalıştırır"
	@echo "  make clean        : Nesne dosyalarını ve çalıştırılabilir dosyayı siler"
	@echo "  make clean-logs   : logs/ altındaki .log ve .csv dosyalarını siler"
	@echo "  make distclean    : Tüm derleme ve log çıktılarını siler"
