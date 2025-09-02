/* $begin tinymain */
/*
 * tiny.c - A simple, iterative HTTP/1.0 Web server that uses the
 *     GET method to serve static and dynamic content.
 *
 * Updated 11/2019 droh
 *   - Fixed sprintf() aliasing issue in serve_static(), and clienterror().
 */
#include "csapp.h"

void doit(int fd);
void read_requesthdrs(rio_t *rp);
int parse_uri(char *uri, char *filename, char *cgiargs);
void serve_static(int fd, char *filename, int filesize);
void get_filetype(char *filename, char *filetype);
void serve_dynamic(int fd, char *filename, char *cgiargs);
void clienterror(int fd, char *cause, char *errnum, char *shortmsg, char *longmsg);

// [1. 서버 구동 루프]
int main(int argc, char **argv){
  int listenfd, connfd;                               // 듣기, 연결 식별자
  char hostname[MAXLINE], port[MAXLINE];              // 클라이언트 주소, 포트 문자열 저장용
  socklen_t clientlen;                                // 주소 구조체 길이
  struct sockaddr_storage clientaddr;                 // IPv4/IPv6 겸용 주소 그릇

   /* 명령행 인자 점검 */
  if (argc != 2)
  {
    fprintf(stderr, "usage: %s <port>\n", argv[0]);
    exit(1);
  }

  listenfd = Open_listenfd(argv[1]);                            // 주어진 포트로 듣기 소켓 열기
  
  while (1){                                                   // 반복형(Iterative) 서버: 한 번에 하나씩 처리
    clientlen = sizeof(clientaddr);
    connfd = Accept(listenfd, (SA *)&clientaddr, &clientlen);                               // 클라이언트 접속 수락
    Getnameinfo((SA *)&clientaddr, clientlen, hostname, MAXLINE, port, MAXLINE, 0);         // 주소를 사람이 읽을 문자열로
    printf("Accepted connection from (%s, %s)\n", hostname, port);
    doit(connfd);                        // 실제 요청 처리
    Close(connfd);                       // 한 열결 끝났으니 닫기
  }
}

// [2. 실제 HTTP 처리]
void doit(int fd){
  // 0. 필요 변수 선언
  int is_static;
  struct stat sbuf;
  char buf[MAXLINE], method[MAXLINE], uri[MAXLINE], version[MAXLINE];
  char filename[MAXLINE], cgiargs[MAXLINE];
  rio_t rio;


  // 1. 요청 라인 1줄 읽기
  Rio_readinitb(&rio, fd);                           // robust 입력버퍼 rio를 소켓 fd에 연결
  Rio_readlineb(&rio, buf, MAXLINE);                // 요청라인 한 줄: "GET /path HTTP/1.x"  
  printf("Request headers: \n");
  printf("%s", buf);
  sscanf(buf, "%s %s %s", method, uri, version);    // method, uri, version 분리
  
  // 2. method가 검사 -> GET이 아니면 에러
  if (strcasecmp(method, "GET")) {                                                          
    clienterror(fd, method, "501", "Not implemented","Tiny does not implement this method");
    return;
  }

  // 3. 헤더 읽기(빈 줄 \r\n 만날 때까지)
  read_requesthdrs(&rio);

  // 4. 정적/동적 판별 
  is_static = parse_uri(uri, filename, cgiargs);
  if (stat(filename, &sbuf) < 0) {                      // 파일 존재 확인
    clienterror(fd, filename, "404", "Not found","Tiny couldn’t find this file");
    return;
  }
  
  // 5. 정적/동적 분기: 권한 체크 후 실제 전송
  if (is_static) {
    if (!(S_ISREG(sbuf.st_mode)) || !(S_IRUSR & sbuf.st_mode)) {          // 정적: 일반 파일 + 읽기권한?
      clienterror(fd, filename, "403", "Forbidden","Tiny couldn’t read the file");
      return;
    }
    serve_static(fd, filename, sbuf.st_size);                               // 헤더 + 파일 본문 전송
  
  } else {
    if (!(S_ISREG(sbuf.st_mode)) || !(S_IXUSR & sbuf.st_mode)) {             // 동적: 일반 파일 + 실행권한?
      clienterror(fd, filename, "403", "Forbidden","Tiny couldn’t run the CGI program");
      return;
    }
    serve_dynamic(fd, filename, cgiargs);                                    // fork/exec CGI, stdout→소켓
  }
}


// [3. 에러 응답 생성]
void clienterror(int fd, char *cause, char *errnum, char *shortmsg, char *longmsg){
  char buf[MAXLINE], body[MAXBUF];

  // 1. body에 HTTP 누적해서 쌓기
  sprintf(body, "<html><title>Tiny Error</title>");
  sprintf(body, "%s<body bgcolor=""ffffff"">\r\n", body);
  sprintf(body, "%s%s: %s\r\n", body, errnum, shortmsg);
  sprintf(body, "%s<p>%s: %s\r\n", body, longmsg, cause);
  sprintf(body, "%s<hr><em>The Tiny Web server</em>\r\n", body);

  // 2. HTTP 응답 출력
  sprintf(buf, "HTTP/1.0 %s %s\r\n", errnum, shortmsg);
  Rio_writen(fd, buf, strlen(buf));
  sprintf(buf, "Content-type: text/html\r\n");
  Rio_writen(fd, buf, strlen(buf));
  sprintf(buf, "Content-length: %d\r\n\r\n", (int)strlen(body));
  Rio_writen(fd, buf, strlen(buf));
  Rio_writen(fd, body, strlen(body));
}

// [4. 헤더 읽고 무시 -> 빈 줄 만나면 멈춤]
void read_requesthdrs(rio_t *rp){
  char buf[MAXLINE];

  Rio_readlineb(rp,buf, MAXLINE);
  while(strcmp(buf, "\r\n")){
    Rio_readlineb(rp, buf, MAXLINE);
    printf("%s", buf);
  }
  return;
}

// [5. HTTP URI 분석 -> 동적/정적 결정 -> 파일 경로(filename)와 CGI 인자(cgiargs) 생성]
int parse_uri(char *uri, char *filename, char *cgiargs){
  
  // 0. 포인터 선언
  char *ptr;

  // 1. 정적 -> 현재 폴더 기준의 파일 경로로 변경
  if(!strstr(uri, "cgi-bin")){
    strcpy(cgiargs, "");                       // CGI 인자 X -> 빈 문자열로 초기화
    strcpy(filename, ".");                     // 파일경로 "./..." 생성 (현재 경로)
    strcat(filename, uri);                     // 예: uri="/home.html" → filename="./home.html"

    if(uri[strlen(uri)-1] == '/')              // IF, uri가 /로 끝남 -> 디폴트 파일 붙임
       strcat(filename, "home.html");
    return 1;                                  // 정적 -> 1 반환

  // 2. 동적
  } else{
    ptr = index(uri, '?');                    // '?' 위치

    // 2-1. '?' 존재 
    if(ptr){
      strcpy(cgiargs, ptr+1);        // ? 뒤쪽을 CGI 인자로 복사
      *ptr = '\0';                   // ? 위치 = 문자열 종료   -> uri는 실행파일 경로 부분(? 앞부분)만 남음

    // 2-1. '?' 존재X
    }else
      strcpy(cgiargs, "");           // CGI 인자는 빈 문자열
    
    strcpy(filename, ".");          // filename을 실행파일 경로로 생성
    strcat(filename, uri);          // +'잘려진 uri'
    return 0;                       // 동적 -> 0 반환
  }
}

// [5. 정적 컨텐츠 전송(서->클)]
void serve_static(int fd, char* filename, int filesize){

  // 0.선언
  int srcfd;
  char *srcp, filetype[MAXLINE], buf[MAXBUF];

  // 1. 응답 헤더 생성 & 전송
  get_filetype(filename, filetype);
  sprintf(buf, "HTTP/1.0 200 OK\r\n");     
  sprintf(buf, "%sServer: Tiny Web Server\r\n", buf);    
  sprintf(buf, "%sConnection: close\r\n", buf);           
  sprintf(buf, "%sContent-length: %d\r\n", buf, filesize); 
  sprintf(buf, "%sContent-type: %s\r\n\r\n", buf, filetype); 
  Rio_writen(fd, buf, strlen(buf));                                  // 조립된 헤더 전체 클라이언트로 전송 
  printf("Response headers:\n");          
  printf("%s", buf);                    

  // 2. 응답 본문(파일 내용) 전송
  srcfd = Open(filename, O_RDONLY, 0);                           // file 읽기전용으로 open
  srcp = Mmap(0, filesize, PROT_READ, MAP_PRIVATE, srcfd, 0);    // filesize 메모리에 매핑, 시작주소 srcp
  Close(srcfd);                                                  // 매핑 완료 -> 닫기(닫아도 매핑 유지)
  Rio_writen(fd, srcp, filesize);                                // 소켓으로 전송
  Munmap(srcp, filesize);                                        // 매핑 해제
}

// [5-1. 헬퍼) 파일 타입]
void get_filetype(char *filename, char *filetype){
  if(strstr(filename, ".html"))                         // "filename"에 ".html" 포함 -> 해당 위치(<-> NULL)
     strcpy(filetype, "text/html");                     //  문자열 타임을 "filetype" 으로 복사
  else if(strstr(filename, ".gif"))
     strcpy(filetype, "image/gif");
  else if (strstr(filename, ".png"))
    strcpy(filetype, "image/png");
  else if (strstr(filename, ".jpg"))
    strcpy(filetype, "image/jpeg");
  else
    strcpy(filetype, "text/plain");                     // 기본값: text/plain(일반 텍스트)
  
}

// [6. 동적 컨텐츠 전송(서->클)]
void serve_dynamic(int fd, char *filename, char *cgiargs){
  char buf[MAXLINE], *emptylist[] = {NULL};

  sprintf(buf, "HTTP/1.0 200 OK\r\n");
  Rio_writen(fd, buf, strlen(buf));                // 상태줄 전송 (서→클)      
  sprintf(buf, "Server: Tiny Web Server\r\n");
  Rio_writen(fd, buf, strlen(buf));                // 서버 이름 헤더 전송 (서→클)

  if(Fork() == 0){                                 // 자식 생성
    setenv("QUERY_STRING", cgiargs, 1);            // 프로그램이 읽을 입력값을 환경변수에 넣기
    Dup2(fd, STDOUT_FILENO);                       // 표준출력(stdout)을 소켓 fd에 직접 연결
    Execve(filename, emptylist, environ);          // 실제 filename 프로그램 실행 시작
  }
  Wait(NULL);                                      // 부모 자식이 다 끝날 때까지 대기 
}