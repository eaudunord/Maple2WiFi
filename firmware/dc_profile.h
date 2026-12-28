// Only submit the exact empty profile form served by Dreamcast Now.
// Unknown markup, duplicate fields, truncated replies and errors fail closed.
#pragma once
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <stdbool.h>
#include <ctype.h>
#define PROFILE_HOST "dreamcast.online"
enum dc_action { HEARTBEAT, LOOKUP, SET_NAME, VERIFY_NAME, COMPLETE };
struct dc_form { char cookie[65],token[65],email[33]; };
enum dc_result { INVALID_FORM, EMPTY_NAME, HAS_NAME };
static bool dc_token(const char *p,char *dst,unsigned min,unsigned max,char end){
    unsigned n=0;
    while(n<max && isalnum((unsigned char)p[n]))n++;
    if(n<min || p[n]!=end)return false;
    memcpy(dst,p,n);dst[n]=0;
    return true;
}
static enum dc_result dc_parse(char *s,const char *hash,struct dc_form *f){
    char action[160];
    if(strlen(hash)!=64)return INVALID_FORM;
    snprintf(action,sizeof(action),"<form method=\"POST\" action=\"/now/configure/%s/\" id=\"configure-form\"",hash);
    char *body=strstr(s,"\r\n\r\n");
    if(!body)return INVALID_FORM;
    const char *form=strstr(body,action);
    if(!form || strstr(form+1,action))return INVALID_FORM;
    const char *end=strstr(form,"</form>");
    if(!end)return INVALID_FORM;
    const char *field="name=\"username\"";
    const char *u=strstr(form,field);
    if(!u || u>=end || strstr(u+strlen(field),field))return INVALID_FORM;
    u+=strlen(field);
    if(!strncmp(u," value=\"",8) && u[8] && u[8]!='"')return HAS_NAME;
    if(!strncmp(u," value=\"\"",9))u+=9;
    const char *blank=" maxlength=\"500\" required id=\"id_username\">";
    if(strncmp(u,blank,strlen(blank)))return INVALID_FORM;
    // Reject attributes before name (including an existing value).
    if(!strstr(body,"<input type=\"text\" name=\"username\""))return INVALID_FORM;
    const char *cookie=s;
    while(cookie<body && strncasecmp(cookie,"\r\nset-cookie: csrftoken=",strlen("\r\nset-cookie: csrftoken=")))cookie++;
    const char *token=strstr(form,"name=\"csrfmiddlewaretoken\" value=\"");
    const char *email=strstr(form,"name=\"email_hash\"");
    if(!cookie || cookie>=body || !token || !email ||
       strstr(email+1,"name=\"email_hash\"") || strstr(token+1,"name=\"csrfmiddlewaretoken\"") ||
       email>=end || token>=end ||
       !dc_token(cookie+strlen("\r\nset-cookie: csrftoken="),f->cookie,32,64,';') ||
       !dc_token(token+strlen("name=\"csrfmiddlewaretoken\" value=\""),f->token,32,64,'"'))return INVALID_FORM;
    email+=strlen("name=\"email_hash\"");
    f->email[0]=0;
    if(!strncmp(email," value=\"",8)){
        if(email[8]!='"' && !dc_token(email+8,f->email,32,32,'"'))return INVALID_FORM;
        for(const char *q=f->email;*q;q++)if(!isxdigit((unsigned char)*q))return INVALID_FORM;
    }else if(strncmp(email," id=\"id_email_hash\">",20))return INVALID_FORM;
    return EMPTY_NAME;
}
static int dc_profile_request(char *out,size_t size,const char *hash,const char *user,
                              const struct dc_form *f,bool post){
    char body[300]="",headers[320]="";
    if(post){
        char encoded[97],*w=encoded;
        for(unsigned i=0;i<32 && user[i];i++){
            unsigned char c=user[i];
            if(isalnum(c) || strchr("-._~",c))*w++=c;
            else w+=sprintf(w,"%%%02X",c);
        }
        *w=0;
        snprintf(body,sizeof(body),"csrfmiddlewaretoken=%s&username=%s&email_hash=%s",f->token,encoded,
                 // Same representation as the troubleshooter with no email.
                 f->email[0]?f->email:"d41d8cd98f00b204e9800998ecf8427e");
        snprintf(headers,sizeof(headers),"Cookie: csrftoken=%s\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: %u\r\n",f->cookie,(unsigned)strlen(body));
    }
    return snprintf(out,size,"%s /now/configure/%s/ HTTP/1.1\r\nHost: " PROFILE_HOST "\r\nConnection: close\r\n%s\r\n%s",
                    post?"POST":"GET",hash,headers,body);
}
