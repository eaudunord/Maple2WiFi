#include "../firmware/dc_profile.h"
#include <assert.h>
#define HASH "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa"
#define RESPONSE "HTTP/1.1 200 OK\r\nSet-Cookie: csrftoken=" HASH ";\r\n\r\n<form method=\"POST\" action=\"/now/configure/" HASH "/\" id=\"configure-form\">" \
    "<input name=\"csrfmiddlewaretoken\" value=\"" HASH "\"><input type=\"text\" name=\"username\""
#define END " maxlength=\"500\" required id=\"id_username\"><input name=\"email_hash\" id=\"id_email_hash\"></form>"
int main(void){
    struct dc_form f={0};
    char buf[768];
    assert(dc_parse(RESPONSE END,HASH,&f)==EMPTY_NAME);
    assert(dc_parse(RESPONSE END,"other",&f)==INVALID_FORM);
    assert(dc_parse(RESPONSE " value=\"Taken\"" END,HASH,&f)==HAS_NAME);
    assert(dc_parse(RESPONSE " value=\"\"" END,HASH,&f)==EMPTY_NAME);
    assert(dc_parse(RESPONSE " disabled" END,HASH,&f)==INVALID_FORM);
    assert(dc_parse(RESPONSE END "<input name=\"email_hash\">",HASH,&f)==INVALID_FORM);
    assert(dc_parse(RESPONSE END "<input name=\"username\">",HASH,&f)==INVALID_FORM);
    assert(dc_parse(RESPONSE,HASH,&f)==INVALID_FORM);
    assert(dc_parse(RESPONSE END+48,HASH,&f)==INVALID_FORM);
    int n=dc_profile_request(buf,sizeof(buf),HASH,"A&B +%", &f,true);
    assert(n>0 && n<(int)sizeof(buf));
    assert(strstr(buf,"Cookie: csrftoken=" HASH "\r\n"));
    assert(strstr(buf,"username=A%26B%20%2B%25&email_hash="));
    assert(strstr(buf,"&email_hash=d41d8cd98f00b204e9800998ecf8427e"));
    strcpy(f.email,"0123456789abcdef0123456789abcdef");
    dc_profile_request(buf,sizeof(buf),HASH,"User",&f,true);
    assert(strstr(buf,"&email_hash=0123456789abcdef0123456789abcdef"));
    puts("DCNow blank, existing, malformed, truncated and URL encoding tests passed");
}
