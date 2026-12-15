/* ref_nuttx.h - schmale Schnittstelle zur unveraenderten NuttX-Referenz (ohne NuttX-Typen). */
#ifndef REF_NUTTX_H
#define REF_NUTTX_H

#include <stdint.h>

#define REF_RX_MAX 1534u        /* 18 + 1514 + 2, siehe stubs/nuttx/config.h */
#define REF_TX_MAX 1532u        /* Grenze beim Anlegen eines Senderahmens */

typedef struct {
    int      frames;            /* Zahl der gesendeten Rahmen */
    uint32_t len[2];
    uint8_t  buf[2][2048];
} ref_tx_t;

typedef struct {
    int      rc;                /* Rueckgabe von bcmf_sdpcm_readframe */
    uint8_t  max_seq;
    int      aborted;           /* Zahl der SDIO-Abbrueche */
    int      answered;          /* Steuerantwort angenommen */
    uint32_t status;
    uint32_t ctl_len;
    uint8_t  ctl[2048];
    int      events;            /* Zahl der Ereignisaufrufe */
    uint32_t event;
    uint8_t  event_hdr[48];
    uint32_t event_len;         /* Ereigniskopf + Daten, wie gemeldet */
    int      has_data;
    long     data_off;          /* Beginn des Ethernet-Rahmens ab Rahmenanfang */
    long     data_len;          /* kann ohne Offset-Pruefung negativ sein */
} ref_rx_t;

void ref_init(void);

/* Vollstaendige Anfrage ueber bcmf_cdc_*. answer_at: 0 = erster, 1 = zweiter Rahmen wird beantwortet. */
int ref_control(uint8_t seq, uint16_t prev_reqid, uint32_t cmd, uint32_t ifidx, int set,
                const char *name, uint8_t *data, uint32_t *len, int answer_at,
                const uint8_t *answer, uint32_t answer_len, uint32_t status, ref_tx_t *tx);

/* Datenrahmen. Rueckgabe 0, -EAGAIN (kein Guthaben) oder -ENOMEM (zu lang). */
int ref_data(uint8_t seq, uint8_t max_seq, const uint8_t *eth, uint32_t len, ref_tx_t *tx);

/* Ereignismaske fuer die gesetzten Bits in want (Nummern 0..128). */
int ref_event_mask(uint8_t seq, uint16_t prev_reqid, const uint8_t want[17], ref_tx_t *tx);

/* Ein Empfang. stream enthaelt mindestens die im Kopf genannte Laenge. */
void ref_rx(const uint8_t *stream, uint32_t n, uint8_t max_seq, int pending, uint16_t reqid,
            uint32_t want_len, ref_rx_t *out);

int ref_buffers_balanced(void);

#endif
