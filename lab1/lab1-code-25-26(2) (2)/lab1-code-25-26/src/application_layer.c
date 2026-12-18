// Application layer protocol implementation

#include "application_layer.h"
#include "link_layer.h"
#include "utils.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>


enum STATE_RECEIVER currentReceiverState = RECEIVER_START;

struct FileData fileData = {0,NULL,0};


int sendPacketControl(unsigned char C, const char* filename, size_t file_size){
    unsigned char L1 = strlen(filename); //bytes of name
    unsigned char L2=0;
    unsigned char* V2= size_t_to_bytes(file_size, &L2);

    unsigned char* controlPacket = (unsigned char*)malloc(5+L1+L2);
    if (controlPacket == NULL) {
        free(V2);
        return -1;
    }
    int index=0;

    controlPacket[index++]=C;

    controlPacket[index++] = FILE_NAME_INDEX;
    controlPacket[index++] = L1;
    memcpy(controlPacket+index, filename, L1);
    index = index+L1;

    controlPacket[index++] = FILE_SIZE_INDEX;
    controlPacket[index++] = L2;
    memcpy(controlPacket+index, V2, L2);
    index += L2;

    free(V2);

    int res = llwrite(controlPacket,index);
    free(controlPacket);
    return res;
}

void applicationLayerTx(const char *filename){
    int bytes_read = 0;
    unsigned char* buffer = (unsigned char*)malloc(MAX_PAYLOAD_SIZE + 20);
    if(buffer == NULL){
        perror("Error allocating buffer");
        return;
    }

    FILE* file = fopen(filename,"rb");
    if(file == NULL){
        perror("Error opening file");
        free(buffer);
        return;
    }

    // get the file_size using fseek and ftell
    fseek(file, 0, SEEK_END);
    size_t file_size = ftell(file); // will return the position of the stream (so if positioned to the end of the file will say how many bytes the file has)
    fseek(file, 0, SEEK_SET);

    if(sendPacketControl(CONTROL_START,filename,file_size) == -1){
        perror("Transmission error: Failed to send the START packet control.");
        fclose(file);
        free(buffer);  
        return;
    }

    size_t totalBytesSent = 0;

    while((bytes_read = fread(buffer,1,MAX_PAYLOAD_SIZE,file)) > 0){
        // send packet data
        unsigned char* packetData = (unsigned char*)malloc(3+bytes_read);

        packetData[0] = DATA_PACKET;
        packetData[1] = bytes_read/256;   //L2 K=256*L2 + L1
        packetData[2]= bytes_read%256;    //L1
        memcpy(packetData+3,buffer,bytes_read);

        int res = llwrite(packetData, bytes_read + 3);
        free(packetData);

        if (res == -1) {
            perror("Transmission error: failed to send data packet");
            break;
        }

        totalBytesSent += bytes_read;
        
        
    }
    

    if(sendPacketControl(CONTROL_END,filename,file_size) == -1){
        perror("Transmission error: Failed to send the START packet control.");
        
    }
    fclose(file);
    free(buffer);  
}

int readPacketControl(unsigned char *packetControl, size_t packetSize){
    if (packetControl == NULL) return -1;

    size_t fileSize = 0;
    char fileName[MAX_FILE_NAME_LENGTH + 1]; // +1 because \0

    size_t index = 1;

    while(index < packetSize){
        unsigned char field_T = packetControl[index++];
        unsigned char field_L = packetControl[index++];

        if(field_L + index > packetSize){
            perror("Field length exceeds packet size");
            return -1;
        }

        switch (field_T)
        {
        case FILE_SIZE_INDEX:
            fileSize = bytes_to_size_t(field_L, packetControl + index);
            break;
        case FILE_NAME_INDEX:
            if(field_L > MAX_FILE_NAME_LENGTH){
                perror("File name too long");
                return -1;
            }
            memcpy(fileName, packetControl +index,field_L);
            fileName[field_L] = '\0';
            break;
        
        default:
            break;
        }

        index += field_L;
    }

    if(packetControl[0] == CONTROL_START){

        fileData.file_size = fileSize;
        fileData.file_name = strdup(fileName); // MALLOC + COPY
        fileData.bytesReaded = 0;
        
        currentReceiverState = RECEIVER_CONTINUE;

        printf("File Name: %s Bytes to receive: %zu\n", fileName, fileSize);
    } else if (packetControl[0] == CONTROL_END){
        printf("--------------End--------------\n");

        if(fileData.file_size != fileData.bytesReaded){
            perror("Size received is not the same as expected");
            return -1;
        }

        if (strcmp(fileData.file_name, fileName) != 0) {
            perror("End packet file name does not match start packet");
            return -1;
        }

        currentReceiverState = RECEIVER_END;
    }

    
    return 0;
}


void applicationLayerRx(const char *filename){
    unsigned char *buf = malloc(MAX_PAYLOAD_SIZE + 20);
    if(buf == NULL){
        perror("Buffer allocation failed");
        return;
    }

    FILE *file = fopen(filename, "wb");
    if(file == NULL){
        perror("Open file error");
        free(buf);
        return;
    }

    size_t totalPacketSize = 0;

    while (currentReceiverState != RECEIVER_END){
        totalPacketSize = llread(buf);

        if(totalPacketSize == -1){
            perror("Error reading from Link layer");
            fclose(file);
            free(buf);
            return;
        }

        if(buf[0] == CONTROL_START || buf[0] == CONTROL_END){

            if(readPacketControl(buf, totalPacketSize) == -1){
                perror("Error reading Packet Control");
                free(buf);
                fclose(file);
                return;
            }

        }else if(buf[0] == DATA_PACKET){
            size_t dataPayloadSize = buf[1] * 256 + buf[2];

            unsigned char *data = buf + 3; // 3 represents the control fields

            fwrite(data, 1, dataPayloadSize, file);

            fileData.bytesReaded += dataPayloadSize;
        }

    }
    
    fclose(file);

    free(buf);
    free(fileData.file_name);
}


void applicationLayer(const char *serialPort, const char *role, int baudRate, int nTries, int timeout, const char *filename)
{
    if(serialPort == NULL || role == NULL || filename == NULL){
        perror("Initialization error: One or more required arguments are NULL.");
        return;
    }

    if(strlen(filename) > MAX_FILE_NAME_LENGTH){
        printf("The length of the given file name is greater than what is supported: %d characters\n", MAX_FILE_NAME_LENGTH);
        return;
    }

    LinkLayer connectionParameters;

    connectionParameters.baudRate = baudRate;
    strncpy(connectionParameters.serialPort, serialPort, sizeof(connectionParameters.serialPort) - 1);
    connectionParameters.role = strcmp(role, "tx") == 0 ? LlTx : LlRx;
    connectionParameters.nRetransmissions = nTries;
    connectionParameters.timeout = timeout;

    if(llopen(connectionParameters) == -1) {
        perror ("Error llopen");
        return;
    }

    if(connectionParameters.role == LlRx){
        applicationLayerRx(filename);  
    }else if(connectionParameters.role == LlTx){
        applicationLayerTx(filename);
    }

    if(llclose() == -1){
        perror("Link layer error: Failed to close the connection.");
    }

}
