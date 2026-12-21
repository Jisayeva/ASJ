# ============================================================
# Isletim Sistemleri Projesi - Uretici/Tuketici + Deadlock Tespiti
# Kullanim:
#   make            -> projeyi derler (bin/isletim_proje olusur)
#   make run1       -> config/experiment1.conf ile calistirir (run1 ... run5)
#   make test_config-> config ayristiricisini deney dosyalariyla test eder
#   make clean      -> derleme ciktilarini siler
# ============================================================

CC      := gcc
CFLAGS  := -std=gnu11 -Wall -Wextra -g -pthread -Isrc
LDFLAGS := -pthread

SRCDIR  := src
OBJDIR  := build
BINDIR  := bin
LOGDIR  := logs
TARGET  := $(BINDIR)/isletim_proje

# src/ altindaki (alt klasorler dahil) tum .c dosyalari otomatik bulunur
SRCS := $(shell find $(SRCDIR) -name '*.c')
OBJS := $(SRCS:$(SRCDIR)/%.c=$(OBJDIR)/%.o)
DEPS := $(OBJS:.o=.d)

.PHONY: all clean test_config

all: $(TARGET)

# Nesne dosyalarini birlestirip calistirilabilir dosyayi olusturur
$(TARGET): $(OBJS)
	@mkdir -p $(BINDIR)
	$(CC) $(OBJS) -o $@ $(LDFLAGS)

# Her .c dosyasini .o dosyasina derler (-MMD: header degisince yeniden derleme icin .d uretir)
$(OBJDIR)/%.o: $(SRCDIR)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

# Deney calistirma: make run1 ... make run5
# Terminal ciktisi hem ekrana yazilir hem logs/ altina kaydedilir (teslim icin gerekli)
run%: $(TARGET)
	@mkdir -p $(LOGDIR)
	./$(TARGET) config/experiment$*.conf 2>&1 | tee $(LOGDIR)/deney$*_cikti.txt

# Yapilandirma ayristiricisini tek basina test eder: make test_config
# (tests/test_config.c, main.c'den bagimsiz oldugu icin src/ disinda tutulur)
test_config: $(BINDIR)/test_config
	./$(BINDIR)/test_config config/experiment*.conf

$(BINDIR)/test_config: tests/test_config.c $(SRCDIR)/config.c $(SRCDIR)/config.h
	@mkdir -p $(BINDIR)
	$(CC) $(CFLAGS) tests/test_config.c $(SRCDIR)/config.c -o $@ $(LDFLAGS)

clean:
	rm -rf $(OBJDIR) $(BINDIR)

-include $(DEPS)
