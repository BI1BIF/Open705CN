"""Check the exact firmware translation tables and lookup routine on a host compiler."""
import os,subprocess,tempfile
from pathlib import Path
root=Path(__file__).resolve().parent.parent
inc=(root/'main/firmware/app/bi_sub.inc').read_text('utf8')
block=inc[inc.index('struct sub_word {'):inc.index('static const char *bi_sub_label(')]
src='#include <string.h>\n#include <stdio.h>\n'+block+r'''
static int check(const char *name,const struct sub_word *table,int n)
{
    int failures=0;
    for (int i=0;i<n;i++) {
        const char *k=table[i].en;
        if (!*k || !*table[i].zh || (i && strcmp(table[i-1].en,k)>=0) ||
            sub_lookup(table,n,k)!=table[i].zh) {
            fprintf(stderr,"unreachable or unsorted %s key %d %s\n",name,i,k);
            failures++;
        }
    }
    const char *test="UNLISTED TEST CONTROL";
    failures+=sub_lookup(table,n,test)!=test;
    printf("%s: %d translations, %d failures\n",name,n,failures);
    return failures;
}
#define CHECK(t) check(#t,t,sizeof(t)/sizeof(t[0]))
int main(void)
{
    int a=CHECK(sub_names),b=CHECK(sub_vals);
    return (a+b)!=0;
}
'''
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'lookup'
    subprocess.run([os.getenv('CC','cc'),'-std=c11','-Wall','-Wextra','-Werror','-O2','-x','c','-','-o',str(exe)],input=src.encode(),check=True)
    subprocess.run([exe],check=True)
