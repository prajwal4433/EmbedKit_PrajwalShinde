# EmbedKit_PrajwalShinde

**Name:** Prajwal Shinde

**Project:** Embedded C Utility Library

## Modules

### 1. UART Frame Parser (`uart_parser.c`)

Implemented a UART frame parser using a state machine. Supports byte-by-byte frame reception, XOR checksum verification, configurable inter-byte timeout, and parser recovery.

## Requirements

- Language: Embedded C / Standard C
- Compiler: GCC
- Standard: C99

## Build Instructions

Compile using:

```bash
gcc -Wall -std=c99 uart_parser.c -o uart_parser
```

Run using:

```bash
./uart_parser
```

## Features

- Byte-by-byte UART frame parsing.
- SOF detection (`0xAA`).
- Command and payload length handling.
- XOR checksum verification.
- Configurable inter-byte timeout.
- Timeout recovery.
- Back-to-back frame reception.
- Timeout disable functionality.

## Testing

Four test cases are demonstrated in the `main()` function.

All source files are intended to compile with zero errors and zero warnings.

## Author

Prajwal Shinde
