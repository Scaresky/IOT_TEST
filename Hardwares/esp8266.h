#ifndef _ESP8266_H
#define _ESP8266_H


void Esp_Init();
void ESP_RECV_Handler(char *data);
void ESP_Function_Handler(char *id, char *value, char *remark);
void MQTT_PUBRAW(char *data);


#endif