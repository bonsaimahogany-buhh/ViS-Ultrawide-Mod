# Proves (or disproves) stretching: finds the horizontal and vertical scale at which the modded
# screenshot best matches the unmodded one, over the centre of the picture. 1.000 / 1.000 = no stretch.
param([Parameter(Mandatory)][string]$Unmodded, [Parameter(Mandatory)][string]$Modded)
# Take both screenshots at the same spot, same window size, saved without cropping. A stretched 21:9
# picture would score about 1.344 horizontally. Corr = how alike the two are at a given scale and
# shift (1 = identical); Run = coarse search over scales, then ever finer steps around the best.
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System; using System.Drawing;
public static class Cmp {
  static float[,] Load(string p){ using(var b=new Bitmap(p)){ var g=new float[b.Width,b.Height];
    for(int y=0;y<b.Height;y++)for(int x=0;x<b.Width;x++){var c=b.GetPixel(x,y);g[x,y]=c.R*.3f+c.G*.59f+c.B*.11f;} return g; } }
  static double Corr(float[,] a,float[,] b,double sx,double sy,int dx,int dy){
    int W=a.GetLength(0),H=a.GetLength(1),w2=b.GetLength(0),h2=b.GetLength(1); double cx=W/2.0,cy=H/2.0,n=0,A=0,B=0,AA=0,BB=0,AB=0;
    for(int y=(int)(H*.10);y<H*.84;y+=2)for(int x=(int)(W*.16);x<W*.60;x+=2){
      double u=cx+(x-cx)*sx+dx,v=cy+(y-cy)*sy+dy; int i=(int)Math.Floor(u),j=(int)Math.Floor(v); if(i<0||j<0||i+1>=w2||j+1>=h2)continue;
      double fx=u-i,fy=v-j,q=(b[i,j]*(1-fx)+b[i+1,j]*fx)*(1-fy)+(b[i,j+1]*(1-fx)+b[i+1,j+1]*fx)*fy,p=a[x,y];
      n++;A+=p;B+=q;AA+=p*p;BB+=q*q;AB+=p*q; }
    return (n*AB-A*B)/Math.Sqrt((n*AA-A*A)*(n*BB-B*B)); }
  public static string Run(string pa,string pb){ var a=Load(pa);var b=Load(pb); double best=-2,bx=1,by=1;int ox=0,oy=0;
    if(a.GetLength(0)!=b.GetLength(0)||a.GetLength(1)!=b.GetLength(1)) return "size mismatch";
    double[] c={.75,.8,.85,.9,.95,1,1.05,1.1,1.15,1.2,1.25,1.3,1.344};
    foreach(var sx in c)foreach(var sy in c){double r=Corr(a,b,sx,sy,0,0);if(r>best){best=r;bx=sx;by=sy;}}
    foreach(var st in new[]{.02,.01,.005,.002,.001}){ bool m=true;int g=0; while(m&&g++<12){m=false; double x0=bx,y0=by;int o0=ox,o1=oy;
      for(int i=-1;i<=1;i++)for(int j=-1;j<=1;j++)for(int k=-1;k<=1;k++)for(int l=-1;l<=1;l++){double r=Corr(a,b,x0+i*st,y0+j*st,o0+k,o1+l);if(r>best+1e-9){best=r;bx=x0+i*st;by=y0+j*st;ox=o0+k;oy=o1+l;m=true;}}}}
    return string.Format("best match: horizontal {0:F3}, vertical {1:F3}, shift {2},{3}, correlation {4:F4}  (at 1.000/1.000: {5:F4}; if stretched to 21:9: {6:F4})",bx,by,ox,oy,best,Corr(a,b,1,1,0,0),Corr(a,b,1.344,1,0,0)); }
}
'@
[Cmp]::Run((Resolve-Path $Unmodded), (Resolve-Path $Modded))
