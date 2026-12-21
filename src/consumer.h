#ifndef CONSUMER_H
#define CONSUMER_H

/* ThreadBilgi, ThreadIstatistik ve thread_ önekli ortak fonksiyonlar için */
#include "producer.h"

/*
 * consumer.h - tüketici iş parçacığı modülü
 *
 * Tüketici thread girdi tamponundan veri alır ve hesaplamayı simüle etmek
 * için aralığı kadar bekler. İşleyici thread (ör. B>C3>A) aynı fonksiyonu
 * kullanır; ek olarak aldığı veriyi çıkış tamponuna ekler.
 */

/* Tüketici ve işleyici thread fonksiyonu, parametre bir ThreadBilgi* olmalıdır */
void *tuketici_calis(void *parametre);

#endif