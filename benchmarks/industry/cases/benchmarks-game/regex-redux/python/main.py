import re
import sys
input_text=sys.stdin.read()
original=len(input_text)
dna=re.sub(r">[^\n]*\n|\n","",input_text)
clean=len(dna)
patterns=("agggtaaa|tttaccct","[cgt]gggtaaa|tttaccc[acg]","a[act]ggtaaa|tttacc[agt]t","ag[act]gtaaa|tttac[agt]ct","agg[act]taaa|ttta[agt]cct","aggg[acg]aaa|ttt[cgt]ccct","agggt[cgt]aa|tt[acg]accct","agggta[cgt]a|t[acg]taccct","agggtaa[cgt]|[acg]ttaccct")
for pattern in patterns:
    print(pattern, sum(1 for _ in re.finditer(pattern,dna)))
for pattern,value in ((r"tHa[Nt]","<4>"),(r"aND|caN|Ha[DS]|WaS","<3>"),(r"a[NSt]|BY","<2>"),(r"<[^>]*>","|"),(r"\|[^|][^|]*\|","-")):
    dna=re.sub(pattern,value,dna)
print()
print(original,clean,len(dna),sep="\n")
