package main
/*
#cgo LDFLAGS: -L${SRCDIR} -lwords
#include <stdlib.h>
#include "words.h"
*/
import "C"
import("fmt";"unsafe")
func main(){
{ strs := []string{"","café","green","head\x00tail"}; var a [4]*C.char; for i,v:=range strs { a[i]=C.CString(v) }; var out uint32; for i:=uint32(0);i<4096;i++{out=(out*31+uint32(C.words_hash(&a[0],4))+i)%1000003}; fmt.Println("short",out); for _,v:=range a {C.free(unsafe.Pointer(v))} }
{ strs := []string{"","éééééééééééééééééééééééééééééééééééééééééééééééééééééééééééééééé","woodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwoodwood","head\x00tailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtailtail"}; var a [4]*C.char; for i,v:=range strs { a[i]=C.CString(v) }; var out uint32; for i:=uint32(0);i<4096;i++{out=(out*31+uint32(C.words_hash(&a[0],4))+i)%1000003}; fmt.Println("long",out); for _,v:=range a {C.free(unsafe.Pointer(v))} }
}
