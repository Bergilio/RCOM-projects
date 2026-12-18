// Link layer protocol implementation

#define _POSIX_SOURCE 1 // POSIX compliant source

#include "link_layer.h"
#include "serial_port.h"
#include "utils.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/time.h>
#include <time.h>
#include <stddef.h>
#include <string.h>

// MISC

/* Saved connection parameters (populated in llopen) */
LinkLayer connectionParametersLink;

int alarmEnabled = FALSE;
int alarmCount = 0;

void alarmHandler(int signal)
{
    alarmEnabled = FALSE;
    alarmCount++;

    printf("Alarm #%d received\n", alarmCount);
}

void alarmDisable(){
    alarm(0);
    alarmCount = 0;
    alarmEnabled = FALSE;
}

/* TX sequence number (Ns) and RX sequence number (Nr) */
static int tx_sequencenumber = 0;
static int rx_sequencenumber = 0;

int nRetransmissions;
int timeout;
 
////////////////////////////////////////////////
// LLOPEN (abrir ligação)
////////////////////////////////////////////////
int llopen(LinkLayer connectionParameters)
{   
    connectionParametersLink = connectionParameters;  // Save connection parameters
    nRetransmissions = connectionParameters.nRetransmissions;
    timeout = connectionParameters.timeout;

    if (openSerialPort(connectionParameters.serialPort, connectionParameters.baudRate) < 0)
    {
        perror("openSerialPort Failed");
        exit(1);
    }

    switch(connectionParameters.role)
    {
        case LlTx:

            alarmCount = 0;
            struct sigaction act = {0};
            act.sa_handler = &alarmHandler;
            if (sigaction(SIGALRM, &act, NULL) == -1)
            {
                perror("sigaction");
                exit(1);
            }

            State_SET_UA_FRAME currentState = STATE_START;

            while (currentState != STATE_STOP && alarmCount < connectionParameters.nRetransmissions)
            {
                if (alarmEnabled == FALSE)
                {
                    /* construir o frame set e enviar */
                    unsigned char setFrame[5];
                    setFrame[0] = FLAG;
                    setFrame[1] = ADDRESS_SEND;
                    setFrame[2] = CONTROL_SET;   
                    setFrame[3] = setFrame[1] ^ setFrame[2];
                    setFrame[4] = FLAG;

                    int written = writeBytesSerialPort(setFrame, 5);
                    printf("llopen(Tx): wrote %d bytes (SET)\n", written);

                    sleep(1);

                    /* armar o alarme para esperar pelo UA */
                    alarm(connectionParameters.timeout);
                    alarmEnabled = TRUE;
                }

                unsigned char byte = 0;
                int bytes_read = readByteSerialPort(&byte);
                printf("llopen(Tx): read %d bytes\n", bytes_read);

                if(bytes_read > 0){
                    currentState = processReceivedByte(currentState, byte, ADDRESS_SEND, CONTROL_UA);
                    printf("llopen(Tx): current state %d\n", currentState);
                }
            }
            printf("llopen(Tx): exited loop with state %d and alarmCount %d\n", currentState, alarmCount);
            alarmDisable();
            break;  // Add missing break statement
            
        case LlRx:
            
                /* lê o frame SET e responde com um frame UA */
                currentState = STATE_START;

                while (currentState != STATE_STOP)
                {
                    unsigned char byte = 0;
                    int bytes_read = readByteSerialPort(&byte);

                    if(bytes_read > 0){
                    currentState = processReceivedByte(currentState, byte, ADDRESS_SEND, CONTROL_SET);
                    }
                }

                /* Depois de receber SET com sucesso, enviar UA */
                unsigned char uaFrame[5];
                uaFrame[0] = FLAG;
                uaFrame[1] = ADDRESS_SEND; 
                uaFrame[2] = CONTROL_UA;
                uaFrame[3] = uaFrame[1] ^ uaFrame[2];
                uaFrame[4] = FLAG;

                int written = writeBytesSerialPort(uaFrame, 5);
                printf("llopen(Rx): wrote %d bytes (UA)\n", written);
                break;
                
    }
    return 0;
}

////////////////////////////////////////////////
// LLWRITE
////////////////////////////////////////////////
int llwrite(const unsigned char *buf, int bufSize)
{
    printf("llwrite: Sending %d bytes\n", bufSize);
    size_t stuffsize;
    unsigned char * stuffBuf = byteStuffing(buf,bufSize, &stuffsize);

    unsigned char * frame = malloc(stuffsize + 6);    // allocate size of the buffer plus the control fields

    frame[0] = FLAG;
    frame [1] = ADDRESS_SEND;

    if (tx_sequencenumber == 0){
        frame[2]=0x00;
    }else if (tx_sequencenumber == 1){
        frame[2]= 0x80;
    }else{
        return -1;
    }

    frame[3]= frame[1]^frame[2];    // bcc1 calculation

    int offset = 4;
    memcpy(frame + offset,stuffBuf, stuffsize);  // start copying right after BCC1
    offset += stuffsize;  // Update offset to point to where BCC2 should go

    int bcc2 = buf[0];
    for(int i =1; i < bufSize; i++){
        bcc2 ^= buf[i];
    }

    if (bcc2 == FLAG) {
        frame = realloc(frame, stuffsize + 8); // +6 campos fixos +2 por stuffing
        frame[offset++] = ESC;
        frame[offset++] = 0x5E;   
    }else if(bcc2 == ESC){
        frame = realloc(frame, stuffsize + 8); 
        frame[offset++] = ESC;
        frame[offset++] = 0x5D;
    }else{
        frame[offset++] = bcc2;
    }
    frame[offset++] = FLAG;

    if(writeBytesSerialPort(frame, offset) < 0){
    free(frame);
    printf("Error in writting bytes to serial port\n");
    return -1;
    }

    alarm(timeout);
    alarmEnabled=TRUE;
    unsigned char receivedControl = 0, receivedAddress = 0;

    State_SET_UA_FRAME currentstate = STATE_START;

    while (currentstate != STATE_STOP && alarmCount <= nRetransmissions){

        unsigned char byte;
        int bytes = readByteSerialPort(&byte);

        if (bytes > 0){
            switch (currentstate){
                case STATE_START:
                    if (byte == FLAG){
                        currentstate = STATE_FLAG;
                    }
                    
                    break;
                case STATE_FLAG:
                    if (byte == ADDRESS_SEND || byte == ADDRESS_RECEIVED){
                        receivedAddress = byte;
                        currentstate = STATE_ADDRESS;
                    }
                    else if(byte != FLAG) currentstate = STATE_START;
                    
                    break;
                case STATE_ADDRESS:
                    if(byte == RR0 || byte == RR1 || byte == REJ0 || byte == REJ1){
                        receivedControl = byte;
                        currentstate = STATE_CONTROL;
                    }else if (byte == FLAG) currentstate = STATE_FLAG;
                    else{
                        currentstate = STATE_START;
                    }
                    
                    break;
                case STATE_CONTROL:
                    if (byte == (receivedControl^receivedAddress)){
                        currentstate = STATE_BCC;
                    }else if(byte==FLAG) currentstate = STATE_FLAG;
                    else{
                        currentstate = STATE_START;
                    }
                    break;
                case STATE_BCC:
                    if (byte == FLAG) currentstate = STATE_STOP;
                    else{
                        currentstate = STATE_START;
                    }
                    
                    break;
                case STATE_STOP:
                    break;
                default:
                    break;
            }
        }


        if(currentstate == STATE_STOP){

            if(receivedControl == RR0 || receivedControl == RR1){   // sucess
                alarmDisable();
                tx_sequencenumber = 1 - tx_sequencenumber;
                free(frame);
                free(stuffBuf);
                return bufSize;
            }else if(receivedControl == REJ0 || receivedControl == REJ1){   // have to resend the frame
                alarmDisable();
                currentstate = STATE_START;
            }
        }


        if(alarmEnabled == FALSE && alarmCount <= nRetransmissions){
            if(writeBytesSerialPort(frame, offset) < 0){
                free(frame);
                free(stuffBuf);
                printf("Error in writting bytes to serial port\n");
                return -1;
            }
            alarm(timeout);
            alarmEnabled = TRUE;
            currentstate = STATE_START;
        }

    }

    alarmDisable();
    free(frame);
    free(stuffBuf);

    return -1;
}

////////////////////////////////////////////////
// LLREAD
////////////////////////////////////////////////
int llread(unsigned char *packet)
{
    State_SET_UA_FRAME currentstate = STATE_START;
    int packetIndex = 0;
    unsigned char controlByteReceived = 0;
    unsigned char responseControlByte = 0; 

    int dataAccepted = 0;

        while (currentstate != STATE_STOP){
        unsigned char byte;
        int bytes = readByteSerialPort(&byte);
        if (bytes > 0){
            switch (currentstate){

                case STATE_START:
                    if (byte == FLAG){
                        currentstate = STATE_FLAG;
                    }
                    packetIndex = 0;
                    break;

                case STATE_FLAG:
                    if (byte == ADDRESS_SEND){
                        currentstate = STATE_ADDRESS;
                    }
                    else if(byte != FLAG) currentstate = STATE_START;
                    break;

                case STATE_ADDRESS:
                    if(byte == CONTROL_FRAME0 || byte == CONTROL_FRAME1) {
                        controlByteReceived = byte;
                        currentstate = STATE_CONTROL;
                    }
                    else if (byte == FLAG){
                        currentstate = STATE_FLAG;
                    }
                    else{
                        currentstate = STATE_START;
                    }
                    break;

                case STATE_CONTROL:
                    if (byte == (ADDRESS_SEND^controlByteReceived)) currentstate = STATE_DATA;
                    else if (byte == FLAG) currentstate = STATE_FLAG;
                    else{
                        currentstate = STATE_START;
                    }
                    break;

                case STATE_DATA:
                    if(byte == FLAG){
                        size_t newSize = 0;
                        unsigned char *destuffed = byteDestuffing(packet, packetIndex, &newSize);
                        
                        if (destuffed == NULL) {
                            currentstate = STATE_START;
                            break;
                        }
                        memcpy(packet, destuffed, newSize);
                        free(destuffed);

                        unsigned char bcc2ByteDestuffed = packet[newSize - 1];
                        unsigned char bcc2ByteExpected = 0;

                        for(int i = 0; i <= (newSize - 2); i++){
                            bcc2ByteExpected ^= packet[i];
                        }

                        if (bcc2ByteDestuffed == bcc2ByteExpected) {
                            if ((rx_sequencenumber == 0 && controlByteReceived == CONTROL_FRAME0) ||
                                (rx_sequencenumber == 1 && controlByteReceived == CONTROL_FRAME1)) { // expected frame 
                                dataAccepted = 1;
                            
                                rx_sequencenumber = 1 - rx_sequencenumber;
                                responseControlByte = (rx_sequencenumber == 0) ? RR0 : RR1;
                            }else{          
                                dataAccepted = 0;                                                       // duplicate frame
                                responseControlByte = (rx_sequencenumber == 0) ? RR0 : RR1;
                            }
                        
                        }else{                                                                          // bad frame reject
                            dataAccepted = 0;
                            if((rx_sequencenumber == 0 && controlByteReceived == CONTROL_FRAME1) ||
                               (rx_sequencenumber == 1 && controlByteReceived == CONTROL_FRAME0)){
                                responseControlByte = (rx_sequencenumber == 0) ? RR0 : RR1; // if its a duplicate
                            }else{
                                responseControlByte = (rx_sequencenumber == 0) ? REJ0 : REJ1;
                            }
                        }

                        unsigned char receiverResponde[5] = {FLAG, ADDRESS_SEND, responseControlByte, ADDRESS_SEND ^ responseControlByte, FLAG};
                        int bytes = writeBytesSerialPort(receiverResponde, 5);
                        printf("Receiver response sent (%d bytes)\n", bytes);

                        if(dataAccepted == 1){
                            printf ("Bytes received: %zu\n", (newSize-1));
                            return (newSize - 1);
                        }

                        packetIndex = 0;

                        printf("Discarded Data\n");
                        currentstate = STATE_START;

                    }else {
                        packet[packetIndex++] = byte;
                    }

                    break;
                default:
                    break;
            }
        }
    }
    return -1;
}

////////////////////////////////////////////////
// LLCLOSE
////////////////////////////////////////////////
int llclose()
{
    if(connectionParametersLink.role == LlRx){  // receiver

        State_SET_UA_FRAME currentstate = STATE_START;

        while (currentstate != STATE_STOP) {

            unsigned char byte;
            int bytes = readByteSerialPort(&byte);

            if (bytes > 0) {
                currentstate = processReceivedByte(currentstate,byte,ADDRESS_SEND,DISC);
            }
        }

        currentstate = STATE_START;

        while (currentstate != STATE_STOP && alarmCount <= nRetransmissions) {
        
            if (alarmEnabled == FALSE) {
                unsigned char cmd_disc[] = {FLAG, ADDRESS_RECEIVED, DISC, ADDRESS_RECEIVED ^ DISC, FLAG};
                if (writeBytesSerialPort(cmd_disc, 5) == -1) {
                    perror("Error writing the command to the serial port\n");
                    fprintf(stderr, "Failed to send command\n");
                    break; // Exit loop on fatal write error
                }            
                alarm(timeout);
                alarmEnabled = TRUE;
            }
        
            unsigned char byte;
            int bytes = readByteSerialPort(&byte);
        
            if (bytes > 0) {
                currentstate = processReceivedByte(currentstate,byte,ADDRESS_RECEIVED,CONTROL_UA); // receive UA response from transmitter
            }
        }

        alarmDisable();
        printf("Disconnected\n");

    }else if(connectionParametersLink.role == LlTx){

        State_SET_UA_FRAME state = STATE_START;

        while (state != STATE_STOP && alarmCount <= nRetransmissions) {
        
            if (alarmEnabled == FALSE) {
                unsigned char cmd_disc[] = {FLAG, ADDRESS_SEND, DISC, ADDRESS_SEND ^ DISC, FLAG};
                if (writeBytesSerialPort(cmd_disc, 5) == -1) {
                    perror("Error writing the command to the serial port\n");
                    fprintf(stderr, "Failed to send command\n");
                    break;
                }           
                alarm(timeout);
                alarmEnabled = TRUE;
            }
        
            unsigned char byte;
            int bytes = readByteSerialPort(&byte);
        
            if (bytes > 0) {
                state= processReceivedByte(state,byte,ADDRESS_RECEIVED,DISC);
            }
        }
        alarmDisable();
        unsigned char cmd_ua[] = {FLAG, ADDRESS_RECEIVED, CONTROL_UA, ADDRESS_RECEIVED ^ CONTROL_UA, FLAG};
        if (writeBytesSerialPort(cmd_ua, 5) == -1) {
            perror("Error writing the command to the serial port\n");
        }
        printf("Disconnected\n");
    }  // transmitter

    if (closeSerialPort() < 0)
    {
        perror("closeSerialPort");
        exit(-1);
    }

    return 0;
}