#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define SOF_BYTE           0xAA
#define MAX_PAYLOAD_SIZE     16
#define DEFAULT_TIMEOUT_MS    50

#define PARSER_WAIT_SOF    0
#define PARSER_RECEIVE_CMD  1
#define PARSER_RECEIVE_LEN  2
#define PARSER_RECEIVE_DATA 3
#define PARSER_RECEIVE_CHECK 4

typedef struct
{
    uint8_t state;
    uint8_t cmd;
    uint8_t len;
    uint8_t payload[MAX_PAYLOAD_SIZE];
    uint8_t data_count;
    uint8_t checksum;
    uint32_t last_byte_time;
    uint32_t timeout_ms;
} UART_ParserTypeDef;

UART_ParserTypeDef uart_parser;

static void UART_Parser_Reset(void)
{
    uart_parser.state =PARSER_WAIT_SOF;
    uart_parser.cmd= 0;
    uart_parser.len=0;
    uart_parser.data_count=0;
    uart_parser.checksum=0;
}

void UART_Parser_Init(uint32_t timeout_ms)
{    memset(&uart_parser,0,sizeof(uart_parser));
    uart_parser.timeout_ms =timeout_ms;
    UART_Parser_Reset();
}

int8_t UART_Parser_FeedByte(uint8_t rx_data, uint32_t current_time)
{
    if ((uart_parser.state!= PARSER_WAIT_SOF) &&
        (uart_parser.timeout_ms !=0))
    {
        if ((current_time - uart_parser.last_byte_time) > uart_parser.timeout_ms)
        {
            UART_Parser_Reset();
            return -2;
        }
    }

    switch (uart_parser.state)
    {
        case PARSER_WAIT_SOF:
            if (rx_data == SOF_BYTE)
            {
                uart_parser.state = PARSER_RECEIVE_CMD;
                uart_parser.last_byte_time = current_time;
            }
            break;

        case PARSER_RECEIVE_CMD:
            uart_parser.cmd =rx_data;
            uart_parser.checksum =rx_data;
            uart_parser.state = PARSER_RECEIVE_LEN;
            uart_parser.last_byte_time =current_time;
            break;

        case PARSER_RECEIVE_LEN:
            if (rx_data > MAX_PAYLOAD_SIZE)
            {
                UART_Parser_Reset();
                return -1;
            }

            uart_parser.len = rx_data;
            uart_parser.checksum ^= rx_data;
            uart_parser.data_count = 0;
            uart_parser.last_byte_time = current_time;

            if (uart_parser.len == 0)
            {
                uart_parser.state = PARSER_RECEIVE_CHECK;
            }
            else
            {
                uart_parser.state = PARSER_RECEIVE_DATA;
            }
            break;

        case PARSER_RECEIVE_DATA:
            uart_parser.payload[uart_parser.data_count] = rx_data;
            uart_parser.checksum ^= rx_data;
            uart_parser.data_count++;
            uart_parser.last_byte_time = current_time;

            if (uart_parser.data_count >= uart_parser.len)
            {
                uart_parser.state = PARSER_RECEIVE_CHECK;
            }
            break;

        case PARSER_RECEIVE_CHECK:
            uart_parser.last_byte_time = current_time;

            if (rx_data == uart_parser.checksum)
            {
                return 1;
            }

            UART_Parser_Reset();
            return -1;

        default:
            UART_Parser_Reset();
            break;
    }

    return 0;
}

static void UART_PrintFrame(void)
{
    uint8_t i;

    printf("FRAME OK CMD=0x%02X LEN=%u PAYLOAD=[", uart_parser.cmd, uart_parser.len);

    for (i = 0U; i < uart_parser.len; i++)
    {
        printf("%02X", uart_parser.payload[i]);
        if (i < (uart_parser.len - 1U))
        {
            printf(" ");
        }
    }

    printf("]\n");
}

void UART_FeedData(uint8_t *rx_buffer, uint32_t *time_buffer, uint16_t data_length)
{
    uint16_t i;
    int8_t status;

    for (i = 0U; i < data_length; i++)
    {
        uint32_t time_gap = 0U;
        uint32_t previous_time = uart_parser.last_byte_time;
        uint8_t timeout_check = (uint8_t)((uart_parser.state != PARSER_WAIT_SOF) &&
                                           (uart_parser.timeout_ms != 0U));

        if (timeout_check != 0U)
        {
            time_gap = time_buffer[i] - previous_time;
        }

        status = UART_Parser_FeedByte(rx_buffer[i], time_buffer[i]);

        printf("t=%3lums   byte=0x%02X   -> ",
               (unsigned long)time_buffer[i], rx_buffer[i]);

        if (status == 1)
        {
            UART_PrintFrame();
            UART_Parser_Reset();
        }
        else if (status == -1)
        {
            printf("CHECKSUM ERROR -- parser reset\n");
        }
        else if (status == -2)
        {
            printf("TIMEOUT (%lums gap > %lums) -- parser reset\n",
                   (unsigned long)time_gap,
                   (unsigned long)uart_parser.timeout_ms);

            /* Re-feed the same byte after timeout reset */
            status = UART_Parser_FeedByte(rx_buffer[i], time_buffer[i]);
            printf("t=%3lums   byte=0x%02X   -> ",
                   (unsigned long)time_buffer[i], rx_buffer[i]);

            if (status == 1)
            {
                UART_PrintFrame();
                UART_Parser_Reset();
            }
            else
            {
                printf("receiving... (re-fed after reset)\n");
            }
        }
        else
        {
            printf("receiving...\n");
        }
    }
}

int main(void)
{
    uint8_t rx_buffer[16];
    uint32_t time_buffer[16];
    uint16_t data_length;

    printf("\nTEST 1: CLEAN VALID FRAME\n");
    printf("Note: XOR of 01 ^ 03 ^ 10 ^ 20 ^ 30 is 02, not 22.\n");
    UART_Parser_Init(DEFAULT_TIMEOUT_MS);
    {
        uint8_t data[] = {0xAA,0x01,0x03,0x10,0x20,0x30,0x02};
        uint32_t time[] = {0,5,10,15,20,25,30};
        memcpy(rx_buffer, data, sizeof(data));
        memcpy(time_buffer, time, sizeof(time));
        data_length = (uint16_t)(sizeof(data) / sizeof(data[0]));
    }
    UART_FeedData(rx_buffer, time_buffer, data_length);

    printf("\nTEST 2: TIMEOUT MID-FRAME AND RECOVERY\n");
    UART_Parser_Init(DEFAULT_TIMEOUT_MS);
    {
        uint8_t data[] = {0xAA,0x01,0x03,0x10,0x10,0xAA,0x05,0x01,0x7F,0x7B};
        uint32_t time[] = {0,5,10,15,200,200,205,210,215,220};
        memcpy(rx_buffer, data, sizeof(data));
        memcpy(time_buffer, time, sizeof(time));
        data_length = (uint16_t)(sizeof(data) / sizeof(data[0]));
    }
    UART_FeedData(rx_buffer, time_buffer, data_length);

    printf("\nTEST 3: TWO VALID FRAMES BACK-TO-BACK\n");
    UART_Parser_Init(DEFAULT_TIMEOUT_MS);
    {
        uint8_t data[] = {0xAA,0x03,0x01,0x55,0x57,0xAA,0x04,0x02,0xAA, 0xBB,0x17};
        uint32_t time[] = {0,5,10,15,20U,25,30,35,40,45,50};
        memcpy(rx_buffer, data, sizeof(data));
        memcpy(time_buffer, time, sizeof(time));
        data_length = (uint16_t)(sizeof(data) / sizeof(data[0]));
    }
    UART_FeedData(rx_buffer,time_buffer, data_length);

    printf("\nTEST 4: TIMEOUT DISABLED\n");
    UART_Parser_Init(0U);
    {
        uint8_t data[] = {0xAA,0x01,0x03,0x10,0x10,0xAA,0x05,0x01,0x7F,0x7B};
        uint32_t time[] = {0,5,10,15,200,200,205,210,215,220};
        memcpy(rx_buffer,data,sizeof(data));
        memcpy(time_buffer,time,sizeof(time));
        data_length = (uint16_t)(sizeof(data)/sizeof(data[0]));
    }
    UART_FeedData(rx_buffer, time_buffer, data_length);
    printf("Timeout is disabled, so no timeout reset was performed.\n");

    return 0;
}
