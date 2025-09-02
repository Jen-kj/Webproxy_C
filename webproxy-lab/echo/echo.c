// echo.c
#include "csapp.h"

void echo(int connfd) {
    rio_t rio;                              // robust I/O를 위한 상태(bufer) 구조체
    char buf[MAXLINE];                     // 한 줄(최대 MAXLINE 바이트) 담을 버퍼
    size_t n;                              // 읽어들인 바이트 수

    Rio_readinitb(&rio, connfd);                                         // connfd에 대해 robust 입력 버퍼 초기화
    while ((n = Rio_readlineb(&rio, buf, MAXLINE)) != 0) {              // 한 줄씩 읽기 (EOF면 0)
        printf("server received %d bytes\n", (int)n); // 디버깅용
        Rio_writen(connfd, buf, n);                                     // 받은 그대로 n바이트 모두 쓰기(에코)
    }
}