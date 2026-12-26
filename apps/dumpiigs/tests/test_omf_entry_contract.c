/* Independent ENTRY wire fixtures. ORCA DumpOBJ 2.0.1 reads F4 as
 * PutNumber(); PutSymbol(); ordinary ORCA linker pass1/pass2 reject it.
 * No Rosetta encoder constructs the input records in this regression. */
#include "lib65816_omf.h"
#include "liblink.h"
#include "dumpiigs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, failures;
#define CHECK(c, msg) do { checks++; if (!(c)) { failures++; fprintf(stderr, "FAIL: %s\n", msg); } } while (0)
static int contains(const uint8_t *data,size_t n,const uint8_t *want,size_t m) {
    for(size_t i=0;i+m<=n;i++) if(!memcmp(data+i,want,m)) return 1;
    return 0;
}
static size_t fixture(uint8_t *out, const uint8_t *body, size_t n, unsigned kind) {
    memset(out, 0, 55+n);
    liblink_write_u32_le(out, (uint32_t)(55+n));
    out[14]=4; out[15]=2; out[20]=(uint8_t)kind; out[34]=1;
    out[40]=44; out[42]=55;
    memcpy(out+55,body,n);
    return 55+n;
}
static void read_fixture(const char *label, const uint8_t *body, size_t n,
                         unsigned kind, const char *name, uint32_t value,
                         int accept) {
    uint8_t data[512]; size_t size=fixture(data,body,n,kind);
    printf("%s\n",label);
    omf_file_t *a=omf_file_read_mem(data,size);
    CHECK((a!=NULL)==accept,"lib65816 acceptance");
    if(a && accept) {
        omf_symbol_t *found=NULL;
        for(size_t i=0;i<a->segments[0].symbol_count;i++)
            if(!strcmp(a->segments[0].symbols[i].name,name)) found=&a->segments[0].symbols[i];
        CHECK(found && found->value==value,"lib65816 ENTRY name and full value");
        if(found && kind==8) CHECK(found->is_entry && !found->exported,
                                 "lib65816 dictionary entry identity");
        if(kind==8 && found) {
            FILE *written=tmpfile();
            CHECK(written && omf_file_write_fp(a,written)==0,"lib65816 dictionary write");
            if(written) {
                uint8_t bytes[1024],want[300]; rewind(written);
                size_t got=fread(bytes,1,sizeof(bytes),written), nl=strlen(name);
                want[0]=0xF4; liblink_write_u32_le(want+1,value);
                want[5]=(uint8_t)nl; memcpy(want+6,name,nl);
                CHECK(contains(bytes,got,want,6+nl),"lib65816 dictionary canonical wire preserved");
                fclose(written);
            }
        }
    }
    omf_file_free(a);
    liblink_omf_file_t *b=liblink_omf_file_read_mem(data,size);
    int good=b && !b->has_error && b->segment_count==1 && !b->segments[0]->parse_degraded;
    CHECK(good==accept,"liblink acceptance without degraded raw fallback");
    if(good && accept) {
        liblink_omf_symbol_t *found=NULL;
        for(size_t i=0;i<b->segments[0]->symbol_count;i++)
            if(!strcmp(b->segments[0]->symbols[i].name,name)) found=&b->segments[0]->symbols[i];
        CHECK(found && found->value==value,"liblink ENTRY name and full value");
        if(found && kind==8) CHECK(found->is_entry && !found->exported,
                                 "liblink dictionary entry identity");
    }
    liblink_omf_file_free(b);
    FILE *f=tmpfile(); CHECK(f!=NULL,"dump tempfile");
    if(f) {
        int rc=dumpiigs_dump_mem(label,data,size,DUMP_MODE_JSON,f);
        CHECK((rc==0)==accept,"dump acceptance");
        if(accept) {
            char text[8192], wanted[300]; rewind(f);
            size_t got=fread(text,1,sizeof(text)-1,f); text[got]=0;
            snprintf(wanted,sizeof(wanted),"\"sym\":\"%s\"",name);
            CHECK(strstr(text,wanted)!=NULL,"dump ENTRY name");
            snprintf(wanted,sizeof(wanted),"\"value\":%u",(unsigned)value);
            CHECK(strstr(text,wanted)!=NULL,"dump ENTRY full value");
        }
        fclose(f);
    }
}
static void writer_fixture(unsigned kind, int load_file) {
    liblink_omf_file_t *f=liblink_omf_file_create();
    f->is_load_file=load_file!=0;
    liblink_segment_t *s=liblink_omf_add_segment(f,"WRITER",(uint16_t)kind);
    uint8_t code[8]={0xEA,0xEA,0xEA,0xEA,0xEA,0xEA,0xEA,0xEA};
    if(kind!=8) liblink_segment_append(s,code,sizeof(code));
    uint32_t value=kind==8?0x12345678:4;
    liblink_segment_add_entry(s,"RUNTIME",value);
    s->entry=kind==8?0:4;
    char path[L_tmpnam]; CHECK(tmpnam(path)!=NULL,"writer temp path");
    CHECK(liblink_omf_file_write(f,path),"liblink ENTRY write");
    liblink_omf_file_free(f);
    FILE *in=fopen(path,"rb"); uint8_t bytes[2048];
    size_t n=in?fread(bytes,1,sizeof(bytes),in):0;
    if(in) fclose(in);
    remove(path);
    CHECK(n>=55,"writer output bytes");
    if(kind==8) {
        const uint8_t want[]={0xF4,0x78,0x56,0x34,0x12,7,'R','U','N','T','I','M','E'};
        CHECK(contains(bytes,n,want,sizeof(want)),"liblink dictionary canonical full-width wire");
        f=liblink_omf_file_read_mem(bytes,n);
        CHECK(f && !f->has_error && f->segment_count==1 && f->segments[0]->symbol_count==1,
              "dictionary ENTRY is not duplicated as an object export");
        if(f && f->segment_count && f->segments[0]->symbol_count)
            CHECK(f->segments[0]->symbols[0].value==value,"dictionary full-width read/write");
        liblink_omf_file_free(f);
    } else {
        size_t start=n>=44?liblink_read_u16_le(bytes+42):n;
        const uint8_t f4[]={0xF4};
        CHECK(!contains(bytes+start,n-start,f4,1),"ordinary object contains no runtime dictionary ENTRY");
        CHECK(n>=40 && liblink_read_u32_le(bytes+36)==4,"explicit header ENTRY preserved");
        f=liblink_omf_file_read_mem(bytes,n);
        CHECK(f && !f->has_error && f->segment_count==1 && f->segments[0]->symbol_count==1
              && f->segments[0]->symbols[0].exported && f->segments[0]->symbols[0].value==4,
              "ordinary entry is one exported positional label");
        liblink_omf_file_free(f);
    }
}
static void reject_header(const uint8_t *body,size_t len,size_t offset,uint8_t value) {
    uint8_t data[512]; size_t n=fixture(data,body,len,8); data[offset]=value;
    omf_file_t *a=omf_file_read_mem(data,n);
    CHECK(a==NULL,"unsupported ENTRY header rejected by lib65816"); omf_file_free(a);
    liblink_omf_file_t *b=liblink_omf_file_read_mem(data,n);
    CHECK(!b || b->has_error,"unsupported ENTRY header rejected by liblink");
    liblink_omf_file_free(b);
    FILE *f=tmpfile(); CHECK(f!=NULL,"unsupported header dump tempfile");
    if(f) { CHECK(dumpiigs_dump_mem("unsupported",data,n,DUMP_MODE_JSON,f)!=0,
                  "unsupported ENTRY header rejected by dump"); fclose(f); }
}
static void reject_writer(void) {
    liblink_omf_file_t *f=liblink_omf_file_create();
    liblink_segment_t *s=liblink_omf_add_segment(f,"AMBIGUOUS",8);
    liblink_segment_add_entry(s,"A",0);
    char path[L_tmpnam]; CHECK(tmpnam(path)!=NULL,"ambiguous writer temp path");
    CHECK(!liblink_omf_file_write(f,path),"liblink refuses ambiguous dictionary output");
    remove(path); liblink_omf_file_free(f);
    omf_file_t *a=omf_file_create();
    omf_segment_t *seg=omf_add_segment(a,"AMBIGUOUS",OMF_KIND_LIBRARY);
    omf_segment_add_symbol(seg,"A",0,false); seg->symbols[0].is_entry=true;
    FILE *out=tmpfile(); CHECK(out!=NULL,"ambiguous writer tempfile");
    if(out) {
        CHECK(omf_file_write_fp(a,out)!=0,"lib65816 refuses ambiguous dictionary output");
        CHECK(ftell(out)==0,"lib65816 refusal precedes output bytes");
        fclose(out);
    }
    seg->kind=OMF_KIND_CODE;
    strcpy(seg->symbols[0].name,"RUNTIME"); seg->symbols[0].name_len=7;
    out=tmpfile(); CHECK(out!=NULL,"wrong kind writer tempfile");
    if(out) { CHECK(omf_file_write_fp(a,out)!=0,"lib65816 refuses dictionary metadata in code"); fclose(out); }
    omf_file_free(a);
}
int main(void) {
    static const uint8_t canonical[]={0xF4,0x78,0x56,0x34,0x12,7,'R','U','N','T','I','M','E',0};
    static const uint8_t legacy[]={0xF4,6,'L','E','G','A','C','Y','N',0,0x56,0x34,0x12,0};
    static const uint8_t mixed[]={0xE6,3,'p','r','e',0,0,'N',0,1,0xEA,
        0xF4,0x78,0x56,0x34,0x12,7,'R','U','N','T','I','M','E',
        0xEF,4,'p','o','s','t',0,0,'N',0,0};
    static const uint8_t ambiguous[]={0xF4,0,0,0,0,1,'A',0};
    static const uint8_t truncated[]={0xF4,0x78,0x56,0x34,0x12,7,'R','U','N'};
    /* Both the correct tail4 walk (one CONST) and wrong tail5 walk (fake
     * legacy ENTRY) reach END. The GLOBAL type position must rule out tail5. */
    static const uint8_t payload[]={0xE6,3,'p','r','e',0,0,'N',0,
        8,0xF4,1,'X','N',0,0,0,0,0};
    read_fixture("foreign canonical dictionary",canonical,sizeof(canonical),8,"RUNTIME",0x12345678,1);
    read_fixture("historical object",legacy,sizeof(legacy),0,"LEGACY",0x123456,1);
    read_fixture("independent symbol layout",mixed,sizeof(mixed),8,"RUNTIME",0x12345678,1);
    read_fixture("ambiguous numeric/name framing",ambiguous,sizeof(ambiguous),8,"",0,0);
    read_fixture("truncated canonical name",truncated,sizeof(truncated),8,"",0,0);
    read_fixture("canonical ENTRY in ordinary object",canonical,sizeof(canonical),0,"",0,0);
    read_fixture("F4 data under a competing symbol walk",payload,sizeof(payload),0,"pre",0,1);
    reject_header(canonical,sizeof(canonical),13,7);
    reject_header(canonical,sizeof(canonical),14,3);
    reject_header(canonical,sizeof(canonical),32,1);
    static const uint8_t nul_name[]={0xF4,0x78,0x56,0x34,0x12,7,'R','U','N',0,'I','M','E',0};
    static const uint8_t nul_alternate[]={0xF4,1,'X','N',0,2,'A',0,0};
    static const uint8_t eof_alternate[]={0xF4,2,'X','Y','N',3,'A','B','C'};
    read_fixture("embedded NUL name",nul_name,sizeof(nul_name),8,"",0,0);
    read_fixture("canonical ENTRY missing END",canonical,sizeof(canonical)-1,8,"",0,0);
    read_fixture("NUL must not select alternate legacy record",nul_alternate,sizeof(nul_alternate),8,"",0,0);
    read_fixture("canonical EOF must not pick legacy fallback",eof_alternate,sizeof(eof_alternate),8,"",0,0);
    read_fixture("historical EOF boundary remains supported",legacy,sizeof(legacy)-1,0,"LEGACY",0x123456,1);
    writer_fixture(8,0);
    writer_fixture(8,1);
    writer_fixture(0,0);
    reject_writer();
    printf("ENTRY contract: %d checks, %d failures\n",checks,failures);
    return failures?1:0;
}
