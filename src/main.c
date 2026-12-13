#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/ip.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <sys/epoll.h>
#include <time.h>
#include <sys/time.h>
#include <stdint.h>

#define MAX_SIZE 256
#define MAX_EVENT 1024
#define MAX_ARGS 256 
#define START_DICT_SIZE  8


const char *PONG = "+PONG\r\n";
const char *PING = "PING";
const char * OK = "+OK\r\n";
const char * nil = "$-1\r\n";
char * arguments[MAX_ARGS];


typedef struct dictEntry {
     char * key ;
	 char * value ;
     int64_t expired_at ;
	 struct dictEntry *next ;
}dictEntry;


typedef struct dict {
     dictEntry **buckets ;
	 unsigned long size ;
	 unsigned long used ;
}dict;

// declare dict as a global variable
dict table ;

void dictInit(void){
    table.size = START_DICT_SIZE;
    table.used = 0;
    table.buckets = calloc(table.size, sizeof(dictEntry *));
}

//djb2 hash function avoid collision 
uint64_t dictGenHash(const char *key) {
    uint64_t h = 5381;
    while(*key) h = h * 33 + (unsigned char)*key++;
    return h;
}

void dictFreeEntry(dictEntry *e){
    free(e->key);
    free(e->value);
    free(e);
}

dictEntry *dictFind(const char *key){
	int  index = (dictGenHash(key)%(table.size));	
	for(dictEntry *entry = table.buckets[index]; entry!=NULL; entry = entry-> next){ //iteration linked list 
		if(strcmp(entry->key, key)==0){
			return entry;
		}
		
	}
	return NULL;
}
void dictAdd(const char *key, const char *value,int64_t expired_at ){
	// set 
	// look if it exists first 
	dictEntry *e = dictFind(key);

	if(e){
		//swap
	    free(e->value);
		e->value = strdup(value);
		e->expired_at = expired_at; // copy the number
		return ;
	}
	else{
	// it doesnt exist so just append it 
	e = calloc(1, sizeof(dictEntry));
	e->key = strdup(key);
	e->value = strdup(value);
	e->expired_at = expired_at;
	unsigned long index = dictGenHash(e->key) % table.size;
	e->next = table.buckets[index];
	table.buckets[index]  = e ;
	table.used++;
	}

	return ;
}


long long get_current_time_ms(){
	struct timeval tv ;
	gettimeofday(&tv, NULL);
    return (long long)tv.tv_sec * 1000 + tv.tv_usec / 1000; // convert to ms 
}




int  command_parser(char * buff){
	
	memset(arguments,0,sizeof(arguments));
	int nb_args = 0 ;
    char *token = strtok(buff,"\r\n");

	if(strncmp(token , "-", 1)==0){
         // simple error 
		 //printf("error message : %s\n", token + 1);
		 arguments[0]= token + 1 ;
		 return -1 ;
	}
	else if (strncmp(token , "+", 1)==0){
		// simple string 
		arguments[0]= token + 1 ;
		return 1 ;
	}
	else if(strncmp(token , "*", 1)==0){
		// array
        token = strtok(NULL, "\r\n");
		int nb_args = atoi(token + 1);

	}
	int i = 0;
	while(token!=NULL){
		
		if(strncmp("$",token,1)==0){
			token= strtok(NULL,"\r\n");
			continue ;
			
		}
		arguments[i]= token;
		token= strtok(NULL,"\r\n");
		i++;

	}
	return i ;

   
}
int client_handler(int epfd, int fd){

	char  buff[MAX_SIZE] ;
	int message_len = recv(fd, buff, MAX_SIZE-1, 0);
	
	if(message_len<=0){ 
		// if recv nothing there is an error no longer listen to this client 
		epoll_ctl(epfd,EPOLL_CTL_DEL,fd,NULL);
		close(fd);
		return -1;
	}
	buff[message_len] = '\0';

	int nb_args = command_parser(buff);
	if(nb_args < 0) {
		// error message
		if(send(fd, arguments[0], strlen(arguments[0]), 0) == -1){
		             printf("Send failed : %s \n", strerror(errno));
			}
		return 0;	
	}
	for(int j = 0 ; j<nb_args ; j++){ printf("%s\n", arguments[j]);}
	
	int i = 0;			 
	
		
		if(strncmp(arguments[i],"ECHO",4)==0){
			 char resp[MAX_SIZE] ;
			 snprintf(resp, MAX_SIZE, "$%d\r\n%s\r\n", strlen(arguments[i+1]),arguments[i+1]);
			 
             if(send(fd,resp,strlen(resp),0)==-1){
				printf("Send failed : %s \n", strerror(errno));
			 }
		}

		if(strncmp(arguments[i],"SET",3)==0){
			// need to serach for this key before 
			//construct the dictentry 
			int64_t expired_at = 0;
			if(nb_args>=4) {
			
				if(strcmp(arguments[i+3], "EX")==0 ){
				    long long  ttl = atoll(arguments[i+4]); 
                    int64_t expired_at = get_current_time_ms() + ttl *(1000) ;
					
			}
			
			   if(strcmp(arguments[i+3], "PX")==0){
				    long long  ttl = atoll(arguments[i+4]); 
                    int64_t expired_at= get_current_time_ms() + ttl ;
					
			   }
			}
			dictAdd(arguments[i+1], arguments[i+2],expired_at);
			
		    
			if(send(fd, OK, strlen(OK), 0) == -1){
		             printf("Send failed : %s \n", strerror(errno));
			}
		}
		// get 	
		else if(strncmp(arguments[i],"GET",3)==0){

			printf("i am inside  get \n");
            char * key = arguments[i+1];
		    dictEntry *e  =  dictFind(key);
			if(e){
				if( e->expired_at > get_current_time_ms() || e->expired_at == 0){

					printf("value is not expired  %lld\n", e->expired_at);
					char resp[MAX_SIZE] ;
				    snprintf(resp, MAX_SIZE, "$%d\r\n%s\r\n", strlen(e->value),e->value);
                   
				    if(send(fd, resp, strlen(resp), 0) == -1){
		               printf("Send failed : %s \n", strerror(errno));

					}
			    }
			
			else{
				if(send(fd, nil, strlen(nil), 0) == -1){
		            printf("Send failed : %s \n", strerror(errno));
					} 
			    }
			}
	
            }
		
	if(strncmp(arguments[i],"PING",4)==0){
			if(send(fd, PONG , strlen(PONG), 0) == -1){
		        printf("Send failed : %s \n", strerror(errno));
		    }
		}
	

   
   return 0;
	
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
	

	// event loop
	// create a epoll kernel datastruct 
	int epfd = epoll_create1(0);
	// make event 
	struct epoll_event ev = { .events = EPOLLIN, .data.fd = server_fd};
	epoll_ctl(epfd,EPOLL_CTL_ADD,server_fd, &ev);  // register server_fd in in the interest list 
    struct epoll_event events[MAX_EVENT];
	
	// dict in global initialize it 
	dictInit();

	while(1){
	
		int ready = epoll_wait(epfd,events ,MAX_EVENT, -1); // give the number of ready fd (they recieve a msg)

		for(int i =0; i<ready;i++){
			int fd = events[i].data.fd ;

			if(fd == server_fd){
				int client_fd =  accept(server_fd,(struct sockaddr *) &client_addr, &client_addr_len);
				if(client_fd == -1){
		        printf("Accept failed: %s ", strerror(errno));
		        continue;
	            }
				struct epoll_event ev = { .events = EPOLLIN, .data.fd = client_fd};
				epoll_ctl(epfd, EPOLL_CTL_ADD,client_fd,&ev);
				printf("Client with fd= %d is accepted and added to interest list \n", client_fd);
		    }
			else{
				printf("we are handling client with  fd= %d\n", fd);
				client_handler(epfd, fd);
			}
		}
	}	
	// out of event loop 
	close(server_fd);
    
	return 0;
}
