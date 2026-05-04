#include <stdio.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "esp_wifi.h"
#include "esp_system.h"
#include "nvs_flash.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "protocol_examples_common.h"
#include "driver/gpio.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_log.h"
#include "mqtt_client.h"

static const char *TAG = "MQTT_CLIENT_LED";

#define MQTT_TOPIC "progetto_iot_ita/salotto/sensore_clima"

//Pin del LED
#define LED_GPIO 21

/* Funzione per accendere/spegnere il LED in base alla temperatura */
void start_led(float temperature, float humidity) {

    gpio_set_level(LED_GPIO, 1); 
    
    /*controllo sulla temperatura, logica LED invertita*/
    if (temperature <= 20.9 && (humidity >= 40.0 && humidity <= 60.9)){
        printf("Temperatura (%.1f C°) o umidità (%.1f) ottime! Spegno LED.\n\n", temperature, humidity);
        gpio_set_level(LED_GPIO, 1);
    } else{
        printf("Temperatura (%.1f C°) o umidità (%.1f) pessime! Accendo LED.\n\n", temperature, humidity);
        gpio_set_level(LED_GPIO, 0);
    }
}

static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data) {
    esp_mqtt_event_handle_t event = event_data;
    esp_mqtt_client_handle_t client = event->client;

    switch ((esp_mqtt_event_id_t)event_id) {
        
        case MQTT_EVENT_CONNECTED:
            ESP_LOGI(TAG, "Connesso a HiveMQ! Mi iscrivo al canale...");
            // Il QoS a 1 garantisce che i messaggi arrivino sempre
            esp_mqtt_client_subscribe(client, MQTT_TOPIC, 1);
            break;

        case MQTT_EVENT_DISCONNECTED:
            ESP_LOGE(TAG, "Disconnesso. La libreria provera' a ricollegarsi da sola.");
            break;

        case MQTT_EVENT_DATA:
            //Gestione messaggio dal Broker
            
            //MQTT fornisce dati grezzi, li copiamo in una stringa "sicura"
            char payload_str[50];
            int copy_len = event->data_len < (sizeof(payload_str) - 1) ? event->data_len : (sizeof(payload_str) - 1);
            strncpy(payload_str, event->data, copy_len);
            payload_str[copy_len] = '\0';

            ESP_LOGI(TAG, "Messaggio Ricevuto: %s", payload_str);

            //Uso sscanf per estrarre la temperatura e l'umidità (separati da trattino)
            float temp_val = 0.0;
            float hum_val = 0.0;
            
            if (sscanf(payload_str, "%f-%f", &temp_val, &hum_val) == 2) {
                start_led(temp_val, hum_val);
            } else {
                ESP_LOGE(TAG, "Errore: Formato pacchetto sconosciuto!");
            }
            break;

        default:
            break;
    }
}

/* Inizializza MQTT */
static void mqtt_app_start(void) {
    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = "mqtt://broker.hivemq.com", 
    };

    esp_mqtt_client_handle_t client = esp_mqtt_client_init(&mqtt_cfg);
    esp_mqtt_client_register_event(client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    esp_mqtt_client_start(client);
}

void app_main(void) {
    ESP_LOGI(TAG, "Avvio sistema Client LED...");

    //Configura il pin del LED come Output
    gpio_reset_pin(LED_GPIO);
    gpio_set_direction(LED_GPIO, GPIO_MODE_OUTPUT);

    //Inizializza la rete
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    ESP_ERROR_CHECK(example_connect());

    //Connessione a HiveMQ
    mqtt_app_start();
}