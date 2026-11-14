#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <pthread.h>

const int MAX_SIZE = 1024;
const int MAX_THREADS = 500;

typedef struct {
	int id ;
	int fd ;
} client_thread_arg ;


void *client_handler(void *arg){
	client_thread_arg* args = (client_thread_arg*)arg;

	int thread_id = args->id;
	int fd = args->fd ;
	

	while(1){

	char  buff[MAX_SIZE] ;

	int message_len = recv(fd, buff, MAX_SIZE-1, 0);
	if(message_len<=0){ break;}
	buff[message_len] = '\0';

	const char *response = "+PONG\r\n";
	const char *request = "PING";

	char * ptr = buff;
	
	while((ptr = strstr(ptr, request))!= NULL){
		
		ptr += strlen(request);
		if(send(fd, response , strlen(response), 0) == -1){
		        printf("Send failed : %s \n", strerror(errno));
		}
    }
	
	}
   close(fd);
   free(args);
   pthread_exit((void*)NULL);
	
}




int main() {
	// Disable output buffering
	setbuf(stdout, NULL);
	setbuf(stderr, NULL);
	
	// You can use print statements as follows for debugging, they'll be visible when running tests.
	printf("Logs from your program will appear here!\n");

	// Uncomment the code below to pass the first stage
	
	 int server_fd, client_addr_len;
	 struct sockaddr_in client_addr;
	
	 server_fd = socket(AF_INET, SOCK_STREAM, 0);
	 if (server_fd == -1) {
	 	printf("Socket creation failed: %s...\n", strerror(errno));
	 	return 1;
	 }
	
	// // Since the tester restarts your program quite often, setting SO_REUSEADDR
	// // ensures that we don't run into 'Address already in use' errors
	int reuse = 1;
	 if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
	 	printf("SO_REUSEADDR failed: %s \n", strerror(errno));
	 	return 1;
	 }
	
	 struct sockaddr_in serv_addr = { .sin_family = AF_INET ,
	 								 .sin_port = htons(6379),
	 								 .sin_addr = { htonl(INADDR_ANY) },
	 								};
	
	 if (bind(server_fd, (struct sockaddr *) &serv_addr, sizeof(serv_addr)) != 0) {
	 	printf("Bind failed: %s \n", strerror(errno));
	 	return 1;
	 }
	
    int connection_backlog = 5;
	if (listen(server_fd, connection_backlog) != 0) {
	 	printf("Listen failed: %s \n", strerror(errno));
	 	return 1;
	 }
	
	printf("Waiting for a client to connect...\n");
	 
	client_addr_len = sizeof(client_addr);
	

	// try it with threads 
	pthread_t threads[MAX_THREADS];
	int thread_ids[MAX_THREADS];
    int client_fd ;
	int i = 0 ;
	// loop client 

	while((client_fd = accept(server_fd , (struct sockaddr *) &client_addr , &client_addr_len))){
       
		if(client_fd == -1){
		   printf("Accept failed: %s ", strerror(errno));
		   
		   continue;;
	    }
	    printf("Client connected\n");
		
		//creat thread 
		client_thread_arg * args = malloc(sizeof(client_thread_arg));
		thread_ids[i]= i ;
		args->id = thread_ids[i];
		args->fd = client_fd ;

		pthread_create(&threads[i],NULL, client_handler, args);
		pthread_detach(&threads[i]); 
		
		i++;
	}	
	int nb_threads = i ;
	
	for(int i=0;i<nb_threads;i++){
		pthread_join(thread_ids[i], NULL);
	}
	


	// out of event loop 
	close(server_fd);
    
	return 0;
}
