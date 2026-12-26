// glibc NSS client for Android's per-network resolver. No privileged port.
#define _GNU_SOURCE
#include <nss.h>
#include <netdb.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <unistd.h>
#include <errno.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/time.h>

enum nss_status _nss_velqi_gethostbyname2_r(const char *name,int af,
    struct hostent *out,char *buf,size_t len,int *err,int *herr) {
    *err=EAGAIN; *herr=TRY_AGAIN;
    size_t n=strlen(name);
    if((af!=AF_INET && af!=AF_INET6) || !n || n>253) return NSS_STATUS_UNAVAIL;
    FILE *f=fopen("/run/velqi/resolver","re");
    if(!f) return NSS_STATUS_UNAVAIL;
    struct sockaddr_un sa={.sun_family=AF_UNIX};
    int ok=fscanf(f,"%100[a-zA-Z0-9-]",sa.sun_path+1);
    fclose(f);
    if(ok!=1) return NSS_STATUS_UNAVAIL;
    int fd=socket(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0);
    if(fd<0) return NSS_STATUS_UNAVAIL;
    struct timeval t={.tv_sec=8};
    setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&t,sizeof t);
    setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&t,sizeof t);
    unsigned char req[255]={af==AF_INET?4:6,(unsigned char)n}, count=0;
    memcpy(req+2,name,n);
    if(connect(fd,(struct sockaddr*)&sa,offsetof(struct sockaddr_un,sun_path)+1+strlen(sa.sun_path+1)) ||
       send(fd,req,n+2,MSG_NOSIGNAL)!=(ssize_t)(n+2) || recv(fd,&count,1,MSG_WAITALL)!=1 || count>16) {
        close(fd); return NSS_STATUS_TRYAGAIN;
    }
    if(!count){ close(fd); *herr=HOST_NOT_FOUND; *err=ENOENT; return NSS_STATUS_NOTFOUND; }
    size_t size=af==AF_INET?4:16, pad=(-(uintptr_t)buf)%sizeof(char*);
    if(len<pad+(count+2)*sizeof(char*)+count*size+n+1) {
        close(fd); *err=ERANGE; *herr=NETDB_INTERNAL; return NSS_STATUS_TRYAGAIN;
    }
    char **addresses=(char**)(buf+pad);
    char *data=(char*)(addresses+count+2);
    ssize_t got=recv(fd,data,count*size,MSG_WAITALL);
    close(fd);
    if(got!=(ssize_t)(count*size)) return NSS_STATUS_TRYAGAIN;
    for(int i=0;i<count;i++) addresses[i]=data+i*size;
    addresses[count]=addresses[count+1]=NULL;
    out->h_aliases=addresses+count+1;
    out->h_addr_list=addresses;
    out->h_name=memcpy(data+count*size,name,n+1);
    out->h_addrtype=af; out->h_length=size;
    *err=0; *herr=NETDB_SUCCESS;
    return NSS_STATUS_SUCCESS;
}
enum nss_status _nss_velqi_gethostbyname_r(const char *name,struct hostent *out,
    char *buf,size_t len,int *err,int *herr) {
    return _nss_velqi_gethostbyname2_r(name,AF_INET,out,buf,len,err,herr);
}
