#include <stdio.h>
#include <stdint.h>
#include <string.h>

/* UART Frame Parser */

#define SOF_BYTE              0xAAU
#define MAX_PAYLOAD_SIZE      16U
#define DEFAULT_TIMEOUT_MS    50U

#define PARSER_WAIT_SOF       0U
#define PARSER_RECEIVE_CMD    1U
#define PARSER_RECEIVE_LEN    2U
#define PARSER_RECEIVE_DATA   3U
#define PARSER_RECEIVE_CHECK  4U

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
    uart_parser.state = PARSER_WAIT_SOF;
    uart_parser.cmd = 0U;
    uart_parser.len = 0U;
    uart_parser.data_count = 0U;
    uart_parser.checksum = 0U;
}

void UART_Parser_Init(uint32_t timeout_ms)
{
    memset(&uart_parser, 0, sizeof(uart_parser));
    uart_parser.timeout_ms = timeout_ms;
    UART_Parser_Reset();
}

int8_t UART_Parser_FeedByte(uint8_t rx_data, uint32_t current_time)
{
    /* Timeout check must be done before processing current byte */
    if ((uart_parser.state != PARSER_WAIT_SOF) &&
        (uart_parser.timeout_ms != 0U))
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
            uart_parser.cmd = rx_data;
            uart_parser.checksum = rx_data;
            uart_parser.state = PARSER_RECEIVE_LEN;
            uart_parser.last_byte_time = current_time;
            break;

        case PARSER_RECEIVE_LEN:
            if (rx_data > MAX_PAYLOAD_SIZE)
            {
                UART_Parser_Reset();
                return -1;
            }

            uart_parser.len = rx_data;
            uart_parser.checksum ^= rx_data;
            uart_parser.data_count = 0U;
            uart_parser.last_byte_time = current_time;

            if (uart_parser.len == 0U)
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
        uint8_t data[] = {0xAAU, 0x01U, 0x03U, 0x10U, 0x20U, 0x30U, 0x02U};
        uint32_t time[] = {0U, 5U, 10U, 15U, 20U, 25U, 30U};
        memcpy(rx_buffer, data, sizeof(data));
        memcpy(time_buffer, time, sizeof(time));
        data_length = (uint16_t)(sizeof(data) / sizeof(data[0]));
    }
    UART_FeedData(rx_buffer, time_buffer, data_length);

    printf("\nTEST 2: TIMEOUT MID-FRAME AND RECOVERY\n");
    UART_Parser_Init(DEFAULT_TIMEOUT_MS);
    {
        uint8_t data[] = {0xAAU, 0x01U, 0x03U, 0x10U, 0x10U,
                          0xAAU, 0x05U, 0x01U, 0x7FU, 0x7BU};
        uint32_t time[] = {0U, 5U, 10U, 15U, 200U,
                           200U, 205U, 210U, 215U, 220U};
        memcpy(rx_buffer, data, sizeof(data));
        memcpy(time_buffer, time, sizeof(time));
        data_length = (uint16_t)(sizeof(data) / sizeof(data[0]));
    }
    UART_FeedData(rx_buffer, time_buffer, data_length);

    printf("\nTEST 3: TWO VALID FRAMES BACK-TO-BACK\n");
    UART_Parser_Init(DEFAULT_TIMEOUT_MS);
    {
        uint8_t data[] = {0xAAU, 0x03U, 0x01U, 0x55U, 0x57U,
                          0xAAU, 0x04U, 0x02U, 0xAAU, 0xBBU, 0x17U};
        uint32_t time[] = {0U, 5U, 10U, 15U, 20U,
                           25U, 30U, 35U, 40U, 45U, 50U};
        memcpy(rx_buffer, data, sizeof(data));
        memcpy(time_buffer, time, sizeof(time));
        data_length = (uint16_t)(sizeof(data) / sizeof(data[0]));
    }
    UART_FeedData(rx_buffer, time_buffer, data_length);

    printf("\nTEST 4: TIMEOUT DISABLED\n");
    UART_Parser_Init(0U);
    {
        uint8_t data[] = {0xAAU, 0x01U, 0x03U, 0x10U, 0x10U,
                          0xAAU, 0x05U, 0x01U, 0x7FU, 0x7BU};
        uint32_t time[] = {0U, 5U, 10U, 15U, 200U,
                           200U, 205U, 210U, 215U, 220U};
        memcpy(rx_buffer, data, sizeof(data));
        memcpy(time_buffer, time, sizeof(time));
        data_length = (uint16_t)(sizeof(data) / sizeof(data[0]));
    }
    UART_FeedData(rx_buffer, time_buffer, data_length);
    printf("Timeout is disabled, so no timeout reset was performed.\n");

    return 0;
}
