/*
 * Lab 2 - FTP Download Application Template
 * Usage: ./download ftp://[<user>:<password>@]<host>/<url-path>
 * Based on RFC959 (FTP) and RFC1738 (URL)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <netdb.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

#define MAX_LENGTH 512
#define FTP_PORT 21


typedef struct {
    char user[MAX_LENGTH];
    char password[MAX_LENGTH];
    char host[MAX_LENGTH];
    char resource_path[MAX_LENGTH];
    char filename[MAX_LENGTH]; // Extracted from the path
} URL;

struct sockaddr_in server_addr;


int download_file(int data_sockfd, const char* filename) {
    int fd = open(filename, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if(fd < 0){
        perror("Failure in creating and opening file");
        return -1;
    }
    int bytes_read;
    char buffer[MAX_LENGTH];
    while((bytes_read=read(data_sockfd,buffer,MAX_LENGTH)) > 0){
        write(fd,buffer,bytes_read);
    }
    close(fd);
    return 0;
}


int send_ftp_command(int sockfd, const char* command) {

    if(!sockfd || !command ){
        perror("Socket file descriptor or command NULL");
        return -1;
    }
    if(write(sockfd,command,strlen(command)) < 0){
        perror("Failure in writing to the socket");
        return -1;
    }
    return 0;
}


int read_ftp_response(int sockfd, char* buffer, size_t buf_size) {
    int code = 0;
    int is_multiline = 0;   //flag to either handle the logic as multiline or single line
   
    while (1) {
        // Read one line (byte by byte loop)
        size_t i = 0;
        char c;
        while (i < buf_size - 1) {
            if (recv(sockfd, &c, 1, 0) <= 0) return -1; // Error or closed
            buffer[i++] = c;
            if (c == '\n') break;
        }
        buffer[i] = '\0';
       
        // Print the line we just read
        printf("%s", buffer);

        // Parse code from this line
        int current_code = 0;
        if (i >= 3) {
            char tmp[4] = {buffer[0], buffer[1], buffer[2], 0};
            current_code = atoi(tmp);
        }

       
        if (code == 0) {
            code = current_code;
            // Check for multiline marker (e.g. "230-")
            if (buffer[3] == '-') {
                is_multiline = 1;
                continue;
            } else {
                // Single line response
                break;
            }
        }
       
        // Logic for subsequent lines in a multiline response
        if (is_multiline) {
           
            if (current_code == code && buffer[3] == ' ') {
                break; // Found the end of the multiline response
            }
           
        }
    }

    return code;
}


int enter_passive_mode(int control_sockfd, char* data_ip) {
    const char *command = "PASV\r\n";
    if(send_ftp_command(control_sockfd, command) < 0){
        return -1;
    }

    char buffer[MAX_LENGTH];
    int status = read_ftp_response(control_sockfd, buffer, MAX_LENGTH);
    if (status <= 0) {
        fprintf(stderr, "Error reading PASV response\n");
        return -1;
    }

    // Localiza '(' e faz parse seguro
    char *p = strchr(buffer, '(');
    if (!p) {
        fprintf(stderr, "Error: PASV response malformed\n");
        return -1;
    }
   
    int nums[6];
    if (sscanf(p + 1, "%d,%d,%d,%d,%d,%d",
               &nums[0], &nums[1], &nums[2], &nums[3], &nums[4], &nums[5]) != 6) {
        fprintf(stderr, "Error: Could not parse PASV numbers\n");
        return -1;
    }

    if (data_ip) {
        sprintf(data_ip, "%d.%d.%d.%d", nums[0], nums[1], nums[2], nums[3]);
    }

    int new_port = nums[4]*256 + nums[5];
    return new_port;
}


int connect_socket(const char* ip, int port) {
    int fd = socket(AF_INET, SOCK_STREAM,0);
    if(fd <0 ){
        perror("Failure in creating socket");
        return -1;
    }
    memset(&server_addr, 0, sizeof(server_addr));

    server_addr.sin_family = AF_INET;

    server_addr.sin_addr.s_addr = inet_addr(ip);

    server_addr.sin_port = htons(port);

    int status = connect(fd, (struct sockaddr *)&server_addr, sizeof(server_addr));

    if(status < 0){
        perror("Failure connecting");
        return -1;
    }

    return fd; // Return socket fd
}



int get_ip_address(const char* hostname, char* ip_buffer) {
    struct hostent *h;
    if ((h = gethostbyname(hostname)) == NULL) {
        herror("gethostbyname()");
        return -1;
    }
    // need to convert the first address from the list to a string
    char *ip_str = inet_ntoa(*((struct in_addr *)h->h_addr_list[0]));
    printf("Host name  : %s\n", h->h_name);
    strcpy(ip_buffer,ip_str);
    return 0;
}



int parse_url(const char* input, URL* url_struct) {
    const char *start = strstr(input, "ftp://");
    if (!start) { 
        perror("No ftp:// in url input"); return -1; 
    }
    start += 6;

    const char *at = strchr(start, '@');
    if (at) {
        const char *colon = strchr(start, ':');
        if (!colon || colon > at) { perror("no user provided or malformed user:password"); return -1; }

        int user_len = colon - start;
        int pass_len = at - (colon + 1);

        // user
        if (user_len >= (int)sizeof(url_struct->user)) user_len = sizeof(url_struct->user) - 1;
        strncpy(url_struct->user, start, user_len);
        url_struct->user[user_len] = '\0';

        // password
        if (pass_len >= (int)sizeof(url_struct->password)) pass_len = sizeof(url_struct->password) - 1;
        strncpy(url_struct->password, colon + 1, pass_len);
        url_struct->password[pass_len] = '\0';

        // host begins after '@'
        start = at + 1;
        const char *slash = strchr(start, '/');
        int host_len = slash ? (slash - start) : (int)strlen(start);

        if (host_len >= (int)sizeof(url_struct->host)) host_len = sizeof(url_struct->host) - 1;
        strncpy(url_struct->host, start, host_len);

        url_struct->host[host_len] = '\0';
    } 
    else {
        // no credentials: host starts at start
        const char *slash = strchr(start, '/');
        int host_len = slash ? (slash - start) : (int)strlen(start);
        if (host_len >= (int)sizeof(url_struct->host)) host_len = sizeof(url_struct->host) - 1;
        strncpy(url_struct->host, start, host_len);
        url_struct->host[host_len] = '\0';

        // set default user
        strcpy(url_struct->user, "anonymous");
        strcpy(url_struct->password,"1234");
        url_struct->user[9] = '\0';
        url_struct->password[4] = '\0';


    }

    const char *path_ptr = strstr(input, url_struct->host);
    if (path_ptr) {
        path_ptr += strlen(url_struct->host); // Move pointer to the end of the host
    }

    // Check if a path actually exists
    if (!path_ptr || *path_ptr != '/') {
        fprintf(stderr, "Error: URL must contain a file path (e.g., /pub/file.txt)\n");
        return -1;
    }

   
    strncpy(url_struct->resource_path, path_ptr, sizeof(url_struct->resource_path) - 1);
    url_struct->resource_path[sizeof(url_struct->resource_path) - 1] = '\0';

    const char *last_slash = strrchr(url_struct->resource_path, '/');
   
    if (last_slash) {
       
        strncpy(url_struct->filename, last_slash + 1, sizeof(url_struct->filename) - 1);
    } else {
        strncpy(url_struct->filename, url_struct->resource_path, sizeof(url_struct->filename) - 1);
    }
    url_struct->filename[sizeof(url_struct->filename) - 1] = '\0';

    return 0;
}



int main(int argc, char** argv) {
    if (argc != 2) {
        printf("Usage: %s ftp://[<user>:<password>@]<host>/<url-path>\n", argv[0]);
        return 1;
    }

    URL url;
    char server_ip[100];
    int control_socket, data_socket;
    int data_port;

    // 1. Parse URL
    if (parse_url(argv[1], &url) != 0) {
        printf("Error parsing URL\n");
        return 1;
    }

    // 2. DNS Resolution
    printf("Resolving hostname: %s...\n", url.host);
    if (get_ip_address(url.host, server_ip) != 0) {
        printf("Error: Could not resolve hostname.\n");
        return 1;
    }
    printf("Server IP: %s\n", server_ip);
   
    // 3. Control Connection (Port 21)
    printf("Connecting to %s on port %d...\n", server_ip, FTP_PORT);
    control_socket = connect_socket(server_ip, FTP_PORT);
    if (control_socket < 0) {
        printf("Error: Could not connect to control socket.\n");
        return 1;
    }

    // Read initial greeting (220)
    char buffer[MAX_LENGTH];
    int status = read_ftp_response(control_socket, buffer, MAX_LENGTH);
    if (status != 220) {
        fprintf(stderr, "Error: Connection failed (Expected 220, got %d)\n", status);
        close(control_socket);
        return 1;
    }

    // 4. Authentication
    char command[MAX_LENGTH + 50];

    // Send USER, if the server responds with 230 then we don't need to send the password
    printf("Logging in as %s...\n", url.user);
    sprintf(command, "USER %s\r\n", url.user);
    send_ftp_command(control_socket, command);
   
    status = read_ftp_response(control_socket, buffer, MAX_LENGTH);
    if (status != 331 && status != 230) {
        fprintf(stderr, "Error: USER failed (Expected 331, got %d)\n", status);
        close(control_socket);
        return 1;
    }
    if(status == 331){
        // Send PASS
        sprintf(command, "PASS %s\r\n", url.password);
        send_ftp_command(control_socket, command);
       
        status = read_ftp_response(control_socket, buffer, MAX_LENGTH);
        if (status != 230) {
            fprintf(stderr, "Error: PASS failed (Expected 230, got %d)\n", status);
            close(control_socket);
            return 1;
        }
    }
   
    printf("Login successful.\n");

    // 5. Passive Mode
    printf("Entering Passive Mode...\n");
    data_port = enter_passive_mode(control_socket, server_ip);
    if (data_port < 0) {
        printf("Error: Failed to enter passive mode.\n");
        close(control_socket);
        return 1;
    }
    printf("Passive mode: Connecting to %s:%d\n", server_ip, data_port);

    // 6. Data Connection
    data_socket = connect_socket(server_ip, data_port);
    if (data_socket < 0) {
        printf("Error: Could not connect to data socket.\n");
        close(control_socket);
        return 1;
    }

    send_ftp_command(control_socket, "TYPE I\r\n");
    status = read_ftp_response(control_socket, buffer, MAX_LENGTH);
    if (status != 200) {
        fprintf(stderr, "Error: TYPE I failed (Expected 200, got %d)\n", status);
        close(data_socket);
        close(control_socket);
        return 1;
    }

    // 7. Request File
    printf("Requesting file: %s\n", url.resource_path);
    sprintf(command, "RETR %s\r\n", url.resource_path);
    send_ftp_command(control_socket, command);
   
    status = read_ftp_response(control_socket, buffer, MAX_LENGTH);
    if (status != 150 && status != 125) {
        fprintf(stderr, "Error: RETR failed (Expected 150 or 125, got %d)\n", status);
        close(data_socket);
        close(control_socket);
        return 1;
    }

    // 8. Download
    printf("Downloading file to: %s\n", url.filename);
    download_file(data_socket, url.filename);
    close(data_socket); // Close data connection immediately after transfer

    // 9. Finish
    // Read 226 (Transfer Complete)
    status = read_ftp_response(control_socket, buffer, MAX_LENGTH);
    if (status != 226) {
        fprintf(stderr, "Warning: Expected 226 Transfer Complete, got %d\n", status);
    } else {
        printf("Transfer Complete.\n");
    }

    // Quit
    sprintf(command, "QUIT\r\n");
    send_ftp_command(control_socket, command);
    read_ftp_response(control_socket, buffer, MAX_LENGTH); // Read 221 Goodbye

    // Close sockets
    close(control_socket);

    return 0;
}