/* GS/OS Loader/Relocation.a Common_INTERSEG substitutes the current load file
 * only for file number 1. Preserve explicit 0/2+ values on the wire; they must
 * never be compacted into cINTERSEG (which implies file 1). */
#include "lib65816_omf.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failed, tested;
static void put16(uint8_t *p, unsigned v) { p[0]=(uint8_t)v;p[1]=(uint8_t)(v>>8); }
static void put32(uint8_t *p, unsigned v) {
    put16(p,v);put16(p+2,v>>16);
}
static unsigned get16(const uint8_t *p) { return p[0]|(unsigned)p[1]<<8; }

static int check_wire(omf_file_t *input, unsigned wanted, const omf_write_opts_t *opts) {
    FILE *fp=tmpfile();
    if(!fp)return 0;
    if(omf_file_write_fp_opts(input,fp,opts)) {fclose(fp);return 0;}
    long end=ftell(fp);
    if(end<=0 || fseek(fp,0,SEEK_SET)) {fclose(fp);return 0;}
    uint8_t *bytes=(uint8_t*)malloc((size_t)end);
    int ok=bytes && fread(bytes,1,(size_t)end,fp)==(size_t)end;
    fclose(fp);
    if(!ok){free(bytes);return 0;}
    size_t p=get16(bytes+42), n=(size_t)end;
    int found=0;
    while(p<n && bytes[p]) {
        size_t step=omf_record_stride(bytes+p,n-p,4,4);
        if(!step){ok=0;break;}
        if(bytes[p]==OMF_REC_INTERSEG) {
            found++;
            if(get16(bytes+p+7)!=wanted)ok=0;
        } else if(bytes[p]==OMF_REC_cINTERSEG) {
            found++;
            if(wanted!=1)ok=0;
        } else if(bytes[p]==OMF_REC_SUPER) {
            /* These cases require full records; external files cannot use
             * the current-file compaction shortcut. */
            ok=0;
        }
        p+=step;
    }
    free(bytes);
    return ok && found==1;
}

int main(void) {
    const unsigned files[]={0,1,2,65535};
    for(unsigned i=0;i<sizeof(files)/sizeof(files[0]);i++) {
        uint8_t source[80]={0};
        /* Independently encoded v2 segment: header55, LCONST4+5, INTERSEG15,
         * END1. No library writer participates in constructing the input. */
        put32(source,80);put32(source+8,4);source[14]=4;source[15]=2;
        put32(source+16,0x10000);put16(source+34,1);
        put16(source+40,44);put16(source+42,55);
        memset(source+44,' ',10);source[54]=0;
        source[55]=0xF2;put32(source+56,4);
        source[60]=0x5C;
        source[64]=0xE3;source[65]=3;put32(source+67,1);
        put16(source+71,files[i]);put16(source+73,1);
        /* A wide target makes current-file output use full INTERSEG too. */
        put32(source+75,0x10000);
        omf_file_t *omf=omf_file_read_mem(source,sizeof(source));
        omf_write_opts_t opts={0};opts.wide_reloc=true;
        int ok=omf && check_wire(omf,files[i],&opts);
        if(files[i]!=1) {
            opts.wide_reloc=false;opts.super_interseg=true;
            ok=ok && check_wire(omf,files[i],&opts);
        }
        tested++;
        if(!ok){printf("FAIL: full INTERSEG file %u survives read/write\n",files[i]);failed++;}
        omf_file_free(omf);
    }
    omf_file_t *omf=omf_file_create();
    omf_segment_t *seg=omf_add_segment(omf,"CURRENT",OMF_KIND_CODE);
    const uint8_t code[]={0x5C,0,0,0};
    omf_segment_append(seg,code,sizeof(code));
    omf_segment_add_interseg(seg,1,3,0,1,0x10000);
    omf_write_opts_t opts={0};opts.wide_reloc=true;
    tested++;
    if(!check_wire(omf,1,&opts)){puts("FAIL: new current-file INTERSEG writes file 1");failed++;}
    omf_file_free(omf);
    printf("%d INTERSEG file-number cases, %d failures\n",tested,failed);
    return failed?1:0;
}
