# ============================================================
# Isletim Sistemleri Projesi - Uretici/Tuketici + Deadlock Tespiti
# Kullanim:
#   make            -> projeyi derler (bin/isletim_proje olusur)
#   make run1       -> config/experiment1.conf ile calistirir (run1 ... run5)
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

.PHONY: all clean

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

clean:
	rm -rf $(OBJDIR) $(BINDIR)

-include $(DEPS)