// Messages with the phone (implementation plan: 通信).
//
// Phone → watch: station, day, config, marine (byte arrays), status (int).
// Watch → phone: hello (byte array: stored station id, days held in today ±3, today) and
// request_day (int, days since 2000-01-01) for days beyond ±3.
#include "app.h"

#define HELLO_RETRY_MS 1500
#define HELLO_MAX_TRIES 12
#define REQUEST_TIMEOUT_MS 10000

static CommHandler s_handler;
static int s_status = -1;
static bool s_received;
static AppTimer *s_hello_timer;
static int s_hello_tries;
static bool s_hello_sent;
static int32_t s_pending_day = -1;
static AppTimer *s_request_timer;

static void prv_notify(int event) {
  if (s_handler) s_handler(event);
}

static void prv_send_hello(void *data);

static void prv_schedule_hello(void) {
  if (s_hello_tries >= HELLO_MAX_TRIES) return;
  s_hello_timer = app_timer_register(HELLO_RETRY_MS, prv_send_hello, NULL);
}

static void prv_send_hello(void *data) {
  s_hello_timer = NULL;
  DictionaryIterator *it;
  if (app_message_outbox_begin(&it) != APP_MSG_OK) {
    prv_schedule_hello();
    return;
  }
  const StationInfo *st = store_station();
  uint8_t b[5];
  b[0] = st->valid ? (uint8_t)st->id[0] : 0;
  b[1] = st->valid ? (uint8_t)st->id[1] : 0;
  b[2] = (uint8_t)store_days_in_window();
  int32_t today = today_jst_day();
  b[3] = today & 0xFF;
  b[4] = (today >> 8) & 0xFF;
  dict_write_data(it, MESSAGE_KEY_hello, b, sizeof(b));
  s_hello_tries++;
  if (app_message_outbox_send() != APP_MSG_OK) prv_schedule_hello();
}

static void prv_request_timeout(void *data) {
  s_request_timer = NULL;
  s_pending_day = -1;
  prv_notify(COMM_EVENT_REQUEST_FAILED);
}

void comm_request_day(int32_t day) {
  if (s_pending_day == day) return;
  if (!comm_phone_connected()) {
    prv_notify(COMM_EVENT_REQUEST_FAILED);
    return;
  }
  DictionaryIterator *it;
  if (app_message_outbox_begin(&it) != APP_MSG_OK) {
    prv_notify(COMM_EVENT_REQUEST_FAILED);
    return;
  }
  dict_write_int32(it, MESSAGE_KEY_request_day, day);
  if (app_message_outbox_send() != APP_MSG_OK) {
    prv_notify(COMM_EVENT_REQUEST_FAILED);
    return;
  }
  s_pending_day = day;
  if (s_request_timer) app_timer_cancel(s_request_timer);
  s_request_timer = app_timer_register(REQUEST_TIMEOUT_MS, prv_request_timeout, NULL);
}

bool comm_request_pending(int32_t day) {
  return s_pending_day == day;
}

bool comm_phone_connected(void) {
  return connection_service_peek_pebble_app_connection();
}

int comm_status(void) {
  return s_status;
}

bool comm_ever_received(void) {
  return s_received;
}

static void prv_inbox(DictionaryIterator *it, void *context) {
  s_received = true;
  if (s_hello_timer) {
    app_timer_cancel(s_hello_timer);
    s_hello_timer = NULL;
  }
  s_hello_tries = HELLO_MAX_TRIES;  // the phone is talking to us: no more hello retries
  Tuple *t;
  if ((t = dict_find(it, MESSAGE_KEY_station))) {
    store_set_station(t->value->data, t->length);
    prv_notify(COMM_EVENT_STATION);
  }
  if ((t = dict_find(it, MESSAGE_KEY_config))) {
    store_set_config(t->value->data, t->length);
    prv_notify(COMM_EVENT_CONFIG);
  }
  if ((t = dict_find(it, MESSAGE_KEY_day))) {
    store_put_day(t->value->data, t->length);
    const uint8_t *raw = (const uint8_t *)t->value;
    int32_t day = raw[0] | (raw[1] << 8);
    if (day == s_pending_day) {
      s_pending_day = -1;
      if (s_request_timer) {
        app_timer_cancel(s_request_timer);
        s_request_timer = NULL;
      }
    }
    prv_notify(COMM_EVENT_DAY);
  }
  if ((t = dict_find(it, MESSAGE_KEY_marine))) {
    store_set_marine(t->value->data, t->length);
    prv_notify(COMM_EVENT_MARINE);
  }
  if ((t = dict_find(it, MESSAGE_KEY_status))) {
    s_status = (int)t->value->int32;
    if (s_status == STATUS_DAY_UNAVAILABLE) {
      s_pending_day = -1;
      prv_notify(COMM_EVENT_REQUEST_FAILED);
    }
    prv_notify(COMM_EVENT_STATUS);
  }
}

static void prv_outbox_failed(DictionaryIterator *it, AppMessageResult reason, void *context) {
  if (dict_find(it, MESSAGE_KEY_hello)) {
    prv_schedule_hello();
  } else if (dict_find(it, MESSAGE_KEY_request_day)) {
    if (s_request_timer) {
      app_timer_cancel(s_request_timer);
      s_request_timer = NULL;
    }
    s_pending_day = -1;
    prv_notify(COMM_EVENT_REQUEST_FAILED);
  }
}

static void prv_outbox_sent(DictionaryIterator *it, void *context) {
  if (dict_find(it, MESSAGE_KEY_hello)) s_hello_sent = true;
}

void comm_init(CommHandler handler) {
  s_handler = handler;
  app_message_register_inbox_received(prv_inbox);
  app_message_register_outbox_failed(prv_outbox_failed);
  app_message_register_outbox_sent(prv_outbox_sent);
  app_message_open(512, 64);
  s_hello_timer = app_timer_register(200, prv_send_hello, NULL);
}
