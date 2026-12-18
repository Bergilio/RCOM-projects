#ifndef UTILS_H
#define UTILS_H

#include <stddef.h>
#include <sys/time.h>
#include "link_layer.h"

#define FLAG 0x7E  
#define ESC  0x7D  

State_SET_UA_FRAME processReceivedByte(State_SET_UA_FRAME state, unsigned char byte, unsigned char expectedAddress, unsigned char expectedControl);

unsigned char * byteStuffing(const unsigned char *buffer, int bufSize, size_t *outSize);

unsigned char * byteDestuffing(const unsigned char *buffer, int bufSize, size_t *outSize);

unsigned char* size_t_to_bytes(size_t value, unsigned char *size);

size_t bytes_to_size_t(unsigned char n, const unsigned char *bytes);

#endif