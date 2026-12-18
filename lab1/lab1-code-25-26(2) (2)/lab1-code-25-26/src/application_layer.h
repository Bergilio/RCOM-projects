// Application layer protocol header.
// DO NOT CHANGE THIS FILE

#ifndef _APPLICATION_LAYER_H_
#define _APPLICATION_LAYER_H_

// Application layer main function.
// Arguments:
//   serialPort: Serial port name (e.g., /dev/ttyS0).
//   role: Application role {"tx", "rx"}.
//   baudrate: Baudrate of the serial port.
//   nTries: Maximum number of frame retries.
//   timeout: Frame timeout.
//   filename: Name of the file to send / receive.

#include "link_layer.h"
#include "utils.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#define DATA_PACKET 2
#define CONTROL_START 1
#define CONTROL_END 3

#define FILE_SIZE_INDEX 0
#define FILE_NAME_INDEX 1

#define MAX_FILE_NAME_LENGTH 50
#define HEADER_SIZE 4

enum STATE_RECEIVER {RECEIVER_START, RECEIVER_CONTINUE, RECEIVER_END};

struct FileData {
    size_t file_size;
    char *file_name;
    size_t bytesReaded;
};

void applicationLayer(const char *serialPort, const char *role, int baudRate,
                      int nTries, int timeout, const char *filename);

#endif // _APPLICATION_LAYER_H_
