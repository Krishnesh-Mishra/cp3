#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <vector>
using Matrix=std::vector<double>;
Matrix matrix(int n,double seed){
    Matrix a(n*n);double t=seed/n/n;
    for(int i=0;i<n;++i)for(int j=0;j<n;++j)a[i*n+j]=t*(i-j)*(i+j);
    return a;
}
double calc(int size){
    int half=size/2,n=half*2;auto a=matrix(n,1),b=matrix(n,2);Matrix t(n*n),d(n*n);
    for(int i=0;i<n;++i)for(int j=0;j<n;++j)t[i*n+j]=b[j*n+i];
    for(int i=0;i<n;++i)for(int j=0;j<n;++j){double v=0;for(int k=0;k<n;++k)v+=a[i*n+k]*t[j*n+k];d[i*n+j]=v;}
    return d[half*n+half];
}
int main(int argc,char** argv){
    if(argc!=2||std::abs(calc(101)+18.67)>0.1)return 1;
    bool phase=std::getenv("CP3_KOSTYA_PHASE");
    if(phase)std::cerr<<"@@kostya:start\n";
    double result=calc(std::stoi(argv[1]));
    if(phase)std::cerr<<"@@kostya:stop\n";
    std::cout<<std::setprecision(17)<<result<<'\n';
}
