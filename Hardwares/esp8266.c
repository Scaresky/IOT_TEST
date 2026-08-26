#include "esp8266.h"
#include "usart.h"
#include "string.h"
#include "stdio.h"
#include "cJSON.h"
#include "stdlib.h"
#include "main.h"
#include "adc.h"
#include "tim.h"
#include "u8g2.h"
#include "display.h"

#define PC_UART huart2
#define ESP_UART huart3


#define MQTT_CLIENTID "S&D460YO5F1JN35&119&46"
#define MQTT_USERNAME "YO12WCEGP18TKMK5"
#define MQTT_PASS "P42F100IL8X42GIC"
#define MQTT_HOST "192.168.1.2"
#define MQTT_PORT 1883
#define MQTT_TOPIC "/119/D460YO5F1JN35/function/get"
#define MQTT_POST "/119/D460YO5F1JN35/property/post"
#define LWT_TOPIC ""
#define LWT_MSG ""


uint8_t PC_DATA;
uint8_t ESP_DATA;
char MQTT_BUF[256];
uint8_t ESP_BUF[256];
uint8_t PC_BUF[32];
int flag = 0;
char arr[256];
int adc_state = 0; 
int light;


void Receive_IT_Init()
{
    HAL_UART_Receive_IT(&PC_UART,&PC_DATA,1);
    HAL_UART_Receive_IT(&ESP_UART,&ESP_DATA,1);
}


void Esp_ConnectAP()
{
    HAL_UART_Transmit(&ESP_UART,(uint8_t*)"AT+CWMODE=1,0\r\n",15,100);
    HAL_Delay(100);
    HAL_UART_Transmit(&ESP_UART,(uint8_t*)"AT+CWJAP=\"NOX\",\"12345678\"\r\n",27,100);
    HAL_Delay(2000);
    HAL_UART_Transmit(&ESP_UART,(uint8_t*)"AT+CWSTATE?\r\n",13,100);
    HAL_Delay(100);
}


void MQTT_Init()
{
    sprintf(MQTT_BUF,"AT+MQTTUSERCFG=0,1,\"%s\",\"%s\",\"%s\",0,0,\"\"\r\n",MQTT_CLIENTID,MQTT_USERNAME,MQTT_PASS);
    HAL_UART_Transmit(&ESP_UART,(uint8_t*)MQTT_BUF,strlen(MQTT_BUF),100);
    HAL_Delay(100);
    memset(MQTT_BUF,0,strlen(MQTT_BUF));

    sprintf(MQTT_BUF,"AT+MQTTCONNCFG=0,600,0,\"%s\",\"%s\",0,0\r\n",LWT_TOPIC,LWT_MSG);
    HAL_UART_Transmit(&ESP_UART,(uint8_t*)MQTT_BUF,strlen(MQTT_BUF),100);
    HAL_Delay(100);
    memset(MQTT_BUF,0,strlen(MQTT_BUF));

    sprintf(MQTT_BUF,"AT+MQTTCONN=0,\"%s\",%d,1\r\n",MQTT_HOST,MQTT_PORT);
    HAL_UART_Transmit(&ESP_UART,(uint8_t*)MQTT_BUF,strlen(MQTT_BUF),100);
    HAL_Delay(2000);
    memset(MQTT_BUF,0,strlen(MQTT_BUF));

    sprintf(MQTT_BUF,"AT+MQTTSUB=0,\"%s\",0\r\n",MQTT_TOPIC);
    HAL_UART_Transmit(&ESP_UART,(uint8_t*)MQTT_BUF,strlen(MQTT_BUF),100);
    HAL_Delay(100);
    memset(MQTT_BUF,0,strlen(MQTT_BUF));

    sprintf(MQTT_BUF,"AT+MQTTCONN?\r\n");
    HAL_UART_Transmit(&ESP_UART,(uint8_t*)MQTT_BUF,strlen(MQTT_BUF),100);
    HAL_Delay(100);
    memset(MQTT_BUF,0,strlen(MQTT_BUF));
}


void MQTT_PUBRAW(char *data)
{
    sprintf(MQTT_BUF,"AT+MQTTPUBRAW=0,\"%s\",%d,0,0\r\n",MQTT_POST,strlen(data));
    HAL_UART_Transmit_DMA(&ESP_UART,(uint8_t*)MQTT_BUF,strlen(MQTT_BUF));
    HAL_Delay(1000);
    HAL_UART_Transmit_DMA(&ESP_UART,(uint8_t*)data,strlen(data));
    HAL_Delay(100);
    memset(MQTT_BUF,0,strlen(MQTT_BUF));
}

void ESP_Function_Handler(char *id, char *value, char *remark)
{
    if (strcmp(id, "switch") == 0)
    {
       GPIO_PinState led_state = (value[0] == '1') ? GPIO_PIN_SET : GPIO_PIN_RESET;
        HAL_GPIO_WritePin(LED0_GPIO_Port, LED0_Pin, led_state);

        cJSON *array = cJSON_CreateArray();
        cJSON *json = cJSON_CreateObject();

        cJSON_AddItemToObject(json, "id", cJSON_CreateString("switch"));
        cJSON_AddItemToObject(json, "remark",cJSON_CreateString(remark));
        cJSON_AddItemToObject(json, "value", cJSON_CreateString(value));

        cJSON_AddItemToArray(array, json);
        char *pub = cJSON_PrintUnformatted(array);
        MQTT_PUBRAW(pub);
        free(pub);
        cJSON_Delete(array);
    }
}


void ESP_RECV_Handler(char *data)
{
    int size = strlen(data);

    char json_str[256];
    // 说明是 Broker主动下发的数据
    int temp = 0;

    // 从Data中摘取json字符串
    for (int i = 0; i < size; i++)
    {
        if (data[i] == ',')
        {
            if (++temp == 3)
            {
                // 获取json数据
                strncpy(json_str, data + i + 1, sizeof(json_str)-1);
                json_str[sizeof(json_str)-1] = '\0';
                break;
            }
        }
    }

    cJSON *json_array = cJSON_Parse(json_str);
    for (int i = 0; i < cJSON_GetArraySize(json_array); i++)
    {
       cJSON *item = cJSON_GetArrayItem(json_array, i);
        if(item == NULL) continue;

        cJSON *id = cJSON_GetObjectItem(item, "id");
        cJSON *value = cJSON_GetObjectItem(item, "value");
        cJSON *remark = cJSON_GetObjectItem(item, "remark");

        ESP_Function_Handler(id->valuestring, value->valuestring, remark->valuestring);
    }
    cJSON_Delete(json_array);
}


void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    static uint8_t PC_COUNT = 0;
    static uint8_t ESP_COUNT = 0;
  if(huart == &PC_UART)
  {
    PC_BUF[PC_COUNT++] = PC_DATA;
    if(PC_COUNT >= 2 && PC_DATA == '\n' && PC_BUF[PC_COUNT-2] == '\r')
    {
        HAL_UART_Transmit(&ESP_UART,PC_BUF,PC_COUNT,100);
        memset(PC_BUF,0,PC_COUNT);
        PC_COUNT = 0;
    }
    HAL_UART_Receive_IT(&PC_UART,&PC_DATA,1);
  }
  else if(huart == &ESP_UART)
  {
    ESP_BUF[ESP_COUNT++] = ESP_DATA;
    if(ESP_COUNT >= 2 && ESP_DATA == '\n' && ESP_BUF[ESP_COUNT-2] == '\r')
    {
        if(strstr((char*)ESP_BUF,"OK") != NULL || strstr((char*)ESP_BUF,"ERROR") != NULL)
        {
            HAL_UART_Transmit(&PC_UART,ESP_BUF,ESP_COUNT,100);
            memset(ESP_BUF,0,ESP_COUNT);
            ESP_COUNT = 0;
        }
        if(strstr((char*)ESP_BUF,"MQTTSUBRECV") != NULL )
        {
            flag = 1;
            strcpy(arr,(char*)ESP_BUF);
            HAL_UART_Transmit(&PC_UART,ESP_BUF,ESP_COUNT,100);
            memset(ESP_BUF,0,ESP_COUNT);
            ESP_COUNT = 0;
        }
    }
    HAL_UART_Receive_IT(&ESP_UART,&ESP_DATA,1);
  }
}


void Upload_Adc()
{
        HAL_ADC_Start(&hadc1);
        HAL_Delay(1);
        uint32_t value = HAL_ADC_GetValue(&hadc1);

        light = 10000 - (value * 5) / 2;

        cJSON *array = cJSON_CreateArray();
        cJSON *json = cJSON_CreateObject();

        cJSON_AddItemToObject(json, "id", cJSON_CreateString("brightness"));
        cJSON_AddNumberToObject(json, "value", light);
        cJSON_AddItemToArray(array, json);
        char *pub = cJSON_PrintUnformatted(array);
        MQTT_PUBRAW(pub);
        free(pub);
        cJSON_Delete(array);
}


void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
 if(htim == &htim2)
 {
    adc_state = 1;
 }
}


void Esp_Init()
{
    Receive_IT_Init();

    Esp_ConnectAP();

    MQTT_Init();

    while(1)
    {
        if(flag == 1)
        {
            ESP_RECV_Handler(arr);
            flag = 0;
            memset(arr,0,256);
        }
        else if(adc_state == 1)
        {
            Upload_Adc();
            char str[30] = "";
            sprintf(str, "BRI: %d cd/m", light);
            u8g2_DrawStr(&u8g2, 0, 30, str);
            u8g2_SendBuffer(&u8g2);
            adc_state = 0;
        }
    }
}