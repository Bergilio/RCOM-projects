#include "link_layer.h"
#include <stdio.h>
#include <stdlib.h>
#include "utils.h"
#include <string.h>

State_SET_UA_FRAME processReceivedByte(State_SET_UA_FRAME state, unsigned char byte, unsigned char expectedAddress, unsigned char expectedControl) {

    switch (state) {
        case STATE_START:
            if (byte == FLAG) state = STATE_FLAG;
            break;

        case STATE_FLAG:
            if (byte == expectedAddress) state = STATE_ADDRESS;
            else if (byte != FLAG) state = STATE_START;
            break;

        case STATE_ADDRESS:
            if (byte == expectedControl) state = STATE_CONTROL;
            else if (byte == FLAG) state = STATE_FLAG;
            else state = STATE_START;
            break;

        case STATE_CONTROL:
            if (byte == (expectedAddress ^ expectedControl)) state = STATE_BCC;
            else if (byte == FLAG) state = STATE_FLAG;
            else state = STATE_START;
            break;

        case STATE_BCC:
            if (byte == FLAG) state = STATE_STOP;
            else state = STATE_START;
            break;

        case STATE_STOP:
            break;
        default:
            break;
    }
    return state;
}

unsigned char * byteDestuffing(const unsigned char *buffer, int bufSize, size_t *outSize) {
    if (buffer == NULL) return NULL;
    
    unsigned char * deStuffed = (unsigned char *) malloc(bufSize);
    if (!deStuffed) return NULL;
    size_t j =0;

    for (size_t i = 0; i < bufSize; i++) {
        if(buffer[i] == ESC){
            if(i + 1 < bufSize){
                if(buffer[i+1] == 0x5E){
                    deStuffed[j++] = FLAG;
                }else if(buffer[i+1] == 0x5D){
                    deStuffed[j++] = ESC;
                }else{
                    deStuffed[j++] = ESC;
                    deStuffed[j++] = buffer[i+1];
                }
                i++;
            }else{ // if ESC is last byte
                deStuffed[j++] = ESC;
            }
        }else{
            deStuffed[j++] = buffer[i];
        }
    }
    if (outSize) *outSize = j;
    if(j < bufSize ){
        unsigned char * tmp = realloc(deStuffed, j);
        // only assign if realloc worked
        if (tmp != NULL) deStuffed = tmp;
    }
    return deStuffed;
}

unsigned char * byteStuffing(const unsigned char *buffer, int bufSize, size_t *outSize) {

    if (buffer == NULL) return NULL;

    // Overallocate: worst case every byte needs stuffing
    unsigned char * newBuffer = (unsigned char *) malloc(2 * bufSize);
    if (!newBuffer) return NULL;

    size_t j = 0; 
    for (size_t i = 0; i < bufSize; i++) {
        if (buffer[i] == FLAG) {
            newBuffer[j++] = ESC;
            newBuffer[j++] = 0x5E;
        } else if (buffer[i] == ESC) {
            newBuffer[j++] = ESC;
            newBuffer[j++] = 0x5D;
        } else {
            newBuffer[j++] = buffer[i];
        }
    }

    if (outSize) *outSize = j;

    //resize buffer using realloc
    if(j < bufSize *2){
        unsigned char * tmp = realloc(newBuffer, j);
        // only assign if realloc worked
        if (tmp != NULL) newBuffer = tmp;
    }
    return newBuffer;
}

unsigned char* size_t_to_bytes(size_t value, unsigned char *size){
    unsigned char static_bytes[sizeof(size_t)];
    unsigned char i = 0;

    do {
        static_bytes[i++] = (unsigned char)(value & 0xFF);  // extract the current byte
        value >>= 8;                        // shift right by 8 bits (1 byte)
    } while (value != 0 && i < sizeof(size_t));

    unsigned char* bytes = malloc(i);
    if (!bytes) return NULL;

    memcpy(bytes, static_bytes, i);

    if (size) *size = i;

    return bytes;
}

size_t bytes_to_size_t(unsigned char n, const unsigned char *bytes) {
    size_t value = 0;
    for (unsigned char i = 0; i < n; i++) {
        value |= ((size_t)bytes[i]) << (8 * i);
    }
    return value;
}