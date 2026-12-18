// Link layer header.
// DO NOT CHANGE THIS FILE

#ifndef _LINK_LAYER_H_
#define _LINK_LAYER_H_

typedef enum
{
    LlTx,
    LlRx,
} LinkLayerRole;

typedef struct
{
    char serialPort[50];
    LinkLayerRole role;
    int baudRate;
    int nRetransmissions;
    int timeout;
} LinkLayer;

typedef enum {STATE_START, STATE_FLAG, STATE_ADDRESS, STATE_CONTROL, STATE_DATA, STATE_BCC, STATE_STOP} State_SET_UA_FRAME;


#define FLAG                    0x7E
#define CONTROL_SET             0x03
#define CONTROL_UA              0x07
#define CONTROL_FRAME0          0x00
#define CONTROL_FRAME1          0x80
#define ADDRESS_SEND            0x03
#define ADDRESS_RECEIVED        0x01
#define RR0                     0xAA
#define RR1                     0xAB
#define REJ0                    0x54
#define REJ1                    0x55
#define DISC                    0x0B

// Size of maximum acceptable payload.
// Maximum number of bytes that application layer should send to link layer.
#define MAX_PAYLOAD_SIZE 1000

// MISC
#define FALSE 0
#define TRUE 1

// Open a connection using the "port" parameters defined in struct linkLayer.
// Return 0 on success or -1 on error.
int llopen(LinkLayer connectionParameters);

// Send data in buf with size bufSize.
// Return number of chars written, or -1 on error.
int llwrite(const unsigned char *buf, int bufSize);

// Receive data in packet.
// Return number of chars read, or -1 on error.
int llread(unsigned char *packet);

// Close previously opened connection and print transmission statistics in the console.
// Return 0 on success or -1 on error.
int llclose();

#endif // _LINK_LAYER_H_
