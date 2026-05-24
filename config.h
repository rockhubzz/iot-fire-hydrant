#pragma once
// ════════════════════════════════════════════════════════════════
//  config.h  —  Non-secret compile-time configuration
// ════════════════════════════════════════════════════════════════

// ── Pin Definitions ──────────────────────────────────────────────
#define FLAME_ANALOG  34
#define WATER_PIN     22
#define DHT_PIN       23
#define MQ2_PIN       35
#define LED_PIN        2
#define RELAY_PIN     13
#define DHT_TYPE      DHT11

// ── MQTT Broker ──────────────────────────────────────────────────
#define MQTT_SERVER          "a1b20a2e42954b748e0b72894819373d.s1.eu.hivemq.cloud"
#define MQTT_PORT            8883
#define MQTT_TOPIC_SENSOR    "hydrant/sensor/01"
#define MQTT_TOPIC_VALVE     "hydrant/valve/control/01"

// ── Firebase Project ─────────────────────────────────────────────
#define FB_PROJECT    "hydrant5-store"
#define FS_PARAMS     "parameters/sensors"
#define FS_VALVE      "control/valve"

// ── Polling Intervals (ms) ───────────────────────────────────────
#define INTERVAL_PARAMS        30000UL   // re-fetch sensor thresholds
#define INTERVAL_CONTROL        5000UL   // re-fetch valve control
#define WARMUP_MS              20000UL   // MQ-2 warm-up time
#define MANUAL_TIMEOUT_MS  (30UL * 60UL * 1000UL)  // 30 min auto-revert

// ── HiveMQ Root CA (ISRG Root X1) ───────────────────────────────
//  Pass to espClient.setCACert(HIVEMQ_CA) for strict TLS validation.
//  Currently the sketch calls espClient.setInsecure() instead;
//  switch when you have a stable cert-rotation strategy.
static const char* HIVEMQ_CA = R"EOF(
-----BEGIN CERTIFICATE-----
MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw
TzELMAkGA1UEBhMCVVMxKTAnBgNVBAoTIEludGVybmV0IFNlY3VyaXR5IFJlc2Vh
cmNoIEdyb3VwMRUwEwYDVQQDEwxJU1JHIFJvb3QgWDEwHhcNMTUwNjA0MTEwNDM4
WhcNMzUwNjA0MTEwNDM4WjBPMQswCQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJu
ZXQgU2VjdXJpdHkgUmVzZWFyY2ggR3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBY
MTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoBggIBAK3oJHP0FDfzm54rVygc
h77ct984kIxuPOZXoHj3dcKi/vVqbvYATyjb3miGbESTtrFj/RQSa78f0uoxmyF+
0TM8ukj13Xnfs7j/EvEhmkvBioZxaUpmZmyPfjxwv60pIgbz5MDmgK7iS4+3mX6U
A5/TR5d8mUgjU+g4rk8Kb4Mu0UlXjIB0ttov0DiNewNwIRt18jA8+o+u3dpjq+sW
T8KOEUt+zwvo/7V3LvSye0rgTBIlDHCNAymg4VMk7BPZ7hm/ELNKjD+Jo2FR3qyH
B5T0Y3HsLuJvW5iB4YlcNHlsdu87kGJ55tukmi8mxdAQ4Q7e2RCOFvu396j3x+UC
B5iPNgiV5+I3lg02dZ77DnKxHZu8A/lJBdiB3QW0KtZB6awBdpUKD9jf1b0SHzUv
KBds0pjBqAlkd25HN7rOrFleaJ1/ctaJxQZBKT5ZPt0m9STJEadao0xAH0ahmbWn
OlFuhjuefXKnEgV4We0+UXgVCwOPjdAvBbI+e0ocS3MFEvzG6uBQE3xDk3SzynTn
jh8BCNAw1FtxNrQHusEwMFxIt4I7mKZ9YIqioymCzLq9gwQbooMDQaHWBfEbwrbw
qHyGO0aoSCqI3Haadr8faqU9GY/rOPNk3sgrDQoo//fb4hVC1CLQJ13hef4Y53CI
rU7m2Ys6xt0nUW7/vGT1M0NPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNV
HRMBAf8EBTADAQH/MB0GA1UdDgQWBBR5tFnme7bl5AFzgAiIyBpY9umbbjANBgkq
hkiG9w0BAQsFAAOCAgEAVR9YqbyyqFDQDLHYGmkgJykIrGF1XIpu+ILlaS/V9lZL
ubhzEFnTIZd+50xx+7LSYK05qAvqFyFWhfFQDlnrzuBZ6brJFe+GnY+EgPbk6ZGQ
3BebYhtF8GaV0nxvwuo77x/Py9auJ/GpsMiu/X1+mvoiBOv/2X/qkSsisRcOj/KK
NFtY2PwByVS5uCbMiogziUwthDyC3+6WVwW6LLv3xLfHTjuCvjHIInNzktHCgKQ5
ORAzI4JMPJ+GslWYHb4phowim57iaztXOoJwTdwJx4nLCgdNbOhdjsnvzqvHu7Ur
TkXWStAmzOVyyghqpZXjFaH3pO3JLF+l+/+sKAIuvtd7u+Nxe5AW0wdeRlN8NwE
CSO02kp84DKMSf3ZCTVzKHkWUWPsI9wr0WLfTNHbQ3qnj3LVAKJ4dJjYFuCNHHnX
XGiXmCw4sAFCZB8IXKS5HM+Taq/3AyH8FiEQmXnuoMJQOFjn9VfGnCbhpFMHMfM
XNNzHZxAHxqNKmIGG6heB4skxI5jgS1P7OXMG8P1OOFCVQ3VlkUMJAyNJV6MPXI
9aGjWN0oNnY6yzn+M9JJjIJmD3yHfpCLHVUPJFWYhKEEqmJFsEwLMiSRCsKSVia
8sXB5ZECkPWJHVKFCHYLMWxsrCaxoHB4lOblGkT8K2fWmrI7TYkJHB4dOwg=
-----END CERTIFICATE-----
)EOF";
