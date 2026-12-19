function matrix(n,seed){const a=new Float64Array(n*n),t=seed/n/n;for(let i=0;i<n;i++)for(let j=0;j<n;j++)a[i*n+j]=t*(i-j)*(i+j);return a;}
function calc(size){const half=Math.floor(size/2),n=half*2,a=matrix(n,1),b=matrix(n,2),t=new Float64Array(n*n),d=new Float64Array(n*n);for(let i=0;i<n;i++)for(let j=0;j<n;j++)t[i*n+j]=b[j*n+i];for(let i=0;i<n;i++)for(let j=0;j<n;j++){let v=0;for(let k=0;k<n;k++)v+=a[i*n+k]*t[j*n+k];d[i*n+j]=v;}return d[half*n+half];}
if(Math.abs(calc(101)+18.67)>.1)throw Error("self-test");
const phase=process.env.CP3_KOSTYA_PHASE;if(phase)console.error("@@kostya:start");const v=calc(Number(process.argv[2]));if(phase)console.error("@@kostya:stop");console.log(v);
