class Tree {
  constructor(left=null, right=null) { this.left=left; this.right=right; }
}
function build(depth) { return depth===0 ? new Tree() : new Tree(build(depth-1),build(depth-1)); }
function count(tree) { return tree.left===null ? 1 : 1+count(tree.left)+count(tree.right); }
const maximum=Math.max(6, Number(process.argv[2])), stretch=maximum+1;
console.log(`stretch tree of depth ${stretch}\t check: ${count(build(stretch))}`);
const longLived=build(maximum);
for(let depth=4;depth<=maximum;depth+=2) {
  const iterations=2**(maximum-depth+4);
  let sum=0;
  for(let i=0;i<iterations;i++) sum+=count(build(depth));
  console.log(`${iterations}\t trees of depth ${depth}\t check: ${sum}`);
}
console.log(`long lived tree of depth ${maximum}\t check: ${count(longLived)}`);
