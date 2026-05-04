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

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_log.h"
#include "mqtt_client.h" //Libreria MQTT
#include <dht.h>         //Libreria del sensore

#include "esp_sleep.h" //Libreria per il deep sleep

static const char *TAG = "MQTT_SENSORE";

#define SENSOR_TYPE DHT_TYPE_AM2301
#define SENSOR_GPIO 1

//Vai su https://www.hivemq.com/demos/websocket-client/? per vedere i dati inviati
#define MQTT_TOPIC "progetto_iot_ita/salotto/sensore_clima"

// Il nostro client MQTT globale
esp_mqtt_client_handle_t mqtt_client;

/* Questa funzione viene chiamata in automatico da ESP-IDF quando succede qualcosa al Wi-Fi o a MQTT */
static void mqtt_event_handler(void *handler_args, esp_event_base_t base, int32_t event_id, void *event_data) {
    switch ((esp_mqtt_event_id_t)event_id) {
        case MQTT_EVENT_CONNECTED:
            ESP_LOGI(TAG, "Connesso con successo al Broker!");
            break;
        case MQTT_EVENT_DISCONNECTED:
            ESP_LOGE(TAG, "Disconnesso dal Broker. Ci riprovo in automatico...");
            break;
        default:
            break;
    }
}

/* Inizializza e avvia la connessione a Hivemq */
static void mqtt_app_start(void) {
    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.address.uri = "mqtt://broker.hivemq.com",
    };

    mqtt_client = esp_mqtt_client_init(&mqtt_cfg);
    esp_mqtt_client_register_event(mqtt_client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    esp_mqtt_client_start(mqtt_client);
}

//Variabili che non vengono cancellate con il deep sleep perche in RTC
RTC_DATA_ATTR static float last_sent_temp = -100.0;
RTC_DATA_ATTR static float last_sent_hum = -100.0;

//Task del sensore
static void temperature_from_sensor_task(void) {
    float temperature, humidity;
    char payload[50]; 

    gpio_set_pull_mode(SENSOR_GPIO, GPIO_PULLUP_ONLY);

    printf("Attendo che il sensore si riscaldi...\n");
    vTaskDelay(pdMS_TO_TICKS(5000)); 

    printf("Interrogo il sensore...\n"); 

    if (dht_read_float_data(SENSOR_TYPE, SENSOR_GPIO, &humidity, &temperature) == ESP_OK) {
        
        //ESP_LOGI(TAG, "SUCCESSO! Umidita: %.1f%% Temp: %.1f C°\n", humidity, temperature);

        float current_temp = temperature;
        float current_hum = humidity;

        // Se la temp o l'umidità cambiano...
        if((int)current_temp != (int)last_sent_temp || (int)current_hum != (int)last_sent_hum){
            //printf("Dato cambiato! Pubblico su MQTT...\n");
            
            last_sent_temp = current_temp;
            last_sent_hum = current_hum;

            //Formatto il messaggio "22.5-60.0"
            snprintf(payload, sizeof(payload), "%.1f-%.1f", current_temp, current_hum);

            //Parametri: Client, Topic, Messaggio, Lunghezza(0=auto), QoS(1), Retain(1)
            //Retain = 1 significa che Mosquitto si terrà in memoria questo messaggio per sempre!
            esp_mqtt_client_publish(mqtt_client, MQTT_TOPIC, payload, 0, 1, 1);
            
            //Diamo tempo 3 sec per poter pubblicare il messaggio prima del deep sleep
            vTaskDelay(pdMS_TO_TICKS(3000));

        } else {
            printf("Dati stabili. Non pubblico nulla.\n");
        }

    } else {
        ESP_LOGE(TAG, "ERRORE: Il sensore non e' pronto.\n");
    }
}

void app_main(void) {
    printf("Risveglio dal deep sleep \n");

    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    ESP_ERROR_CHECK(example_connect());

    mqtt_app_start();

    //Chiamata funzione per il sensore
    temperature_from_sensor_task();

    printf("Entro in deep sleep per 10 secondi... \n");
    esp_sleep_enable_timer_wakeup(10 * 1000000ULL);

    esp_deep_sleep_start();
}