#include "csapp.h"

int main(int argc, char **argv){
    int clientfd;
    char *host, *port, buf[MAXLINE];
    rio_t rio;


    // 인자 점검: 프로그램 이름 + host + port 총 3개가 아니면 사용법 출력 후 종료
    if(argc != 3){
        fprintf(stderr, "usage: %s <host> <port>\n", argv[0]);
        exit(0);
    }
    host = argv[1];
    port = argv[2];

    clientfd = Open_clientfd(host, port);           // 서버로 TCP 연결 시도: DNS→socket()→connect()까지 한 번에 처리
    Rio_readinitb(&rio, clientfd);                  // rio 입력 버퍼를 소켓에 연결: 이후 Rio_readlineb로 '한 줄'씩 안정적으로 읽을 수 있음

    
    // 표준입력에서 한 줄 읽기 → 서버로 전송 → 서버가 돌려준 한 줄 수신 → 화면에 출력
    while (Fgets(buf, MAXLINE, stdin) != NULL){
        Rio_writen(clientfd, buf, strlen(buf));
        Rio_readlineb(&rio, buf, MAXLINE);
        Fputs(buf, stdout);
    }
    Close(clientfd);
    exit(0);
}