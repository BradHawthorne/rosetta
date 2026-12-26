#!/usr/bin/env python3
"""_Bool calls, returns, and local initializers normalize complete scalar values."""
import sys
import test_builtin_values as values


def program(name, declarations, body, expected=1):
    return {
        "name": name, "lang": "c", "runtime": True,
        "src": declarations + "\nvoid main(void) { volatile int *out=(int*)VH_RESULT; "
               + body + " }",
        "asserts": [(values.RES, 16, expected)],
    }


values.CASES = [
    program("bool_arg_word", "int accept(_Bool b) { return b; }", "*out=accept(256);"),
    program("bool_arg_zero", "int accept(_Bool b) { return b; }", "*out=accept(0);", 0),
    program("bool_arg_char", "int accept(_Bool b) { return b; }", "signed char c=-1; *out=accept(c);"),
    program("bool_arg_long", "int accept(_Bool b) { return b; }", "*out=accept(65536L);"),
    program("bool_arg_quad", "int accept(_Bool b) { return b; }", "*out=accept(4294967296LL);"),
    program("bool_arg_float", "int accept(_Bool b) { return b; }", "*out=accept(0.5);"),
    program("bool_arg_negative_zero", "int accept(_Bool b) { return b; }", "*out=accept(-0.0);", 0),
    program("bool_arg_pointer", "int accept(_Bool b) { return b; }", "*out=accept((int*)65536L);"),
    program("bool_arg_indirect", "int accept(_Bool b) { return b; }", "int (*f)(_Bool)=accept; *out=f(256);"),
    program("bool_arg_neighbors", "int accept(int a, _Bool b, int c) { return a+b+c; }", "*out=accept(20,0.5,21);", 42),
    program("bool_arg_repeated", "int accept(_Bool b) { return b; }", "int i; int n=0; for(i=0;i<12;i++) n+=accept(0.5); *out=n;", 12),
    program("bool_return_word", "_Bool result(void) { return 256; }", "*out=result();"),
    program("bool_return_long", "_Bool result(void) { return 65536L; }", "*out=result();"),
    program("bool_return_quad", "_Bool result(void) { return 4294967296LL; }", "*out=result();"),
    program("bool_return_float", "_Bool result(void) { return 0.5; }", "*out=result();"),
    program("bool_return_zero", "_Bool result(void) { return -0.0; }", "*out=result();", 0),
    program("bool_return_side_effect", "int n; _Bool result(void) { return ++n; }", "int b=result(); *out=10*b+n;", 11),
    program("bool_array_init", "", "long x=65536L; _Bool b[2]={x,256}; *out=b[0]+b[1];", 2),
    program("bool_struct_init", "struct S { _Bool b; int guard; };", "double x=0.5; struct S s={x,41}; *out=s.b+s.guard;", 42),
    program("bool_compound_literal", "", "long x=65536L; *out=(_Bool){x};"),
    program("bool_compound_expression", "", "double x=0.25; *out=(_Bool){x+0.25};"),
    program("bool_array_zero", "", "_Bool b[3]={0L,-0.0,(int*)0}; *out=b[0]+b[1]+b[2];", 0),
    program("bool_typedef", "typedef _Bool flag; flag result(flag b) { return b; }", "*out=result(4294967296LL);"),
]


if __name__ == "__main__":
    sys.exit(values.main())
