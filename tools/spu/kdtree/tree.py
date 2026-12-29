import pickle,struct
pages,J=pickle.load(open('jobs.pkl','rb')); t=J[4][8]; p=0; puts=[]
b=[l.split() for l in open('b.txt')]; st=[i for i,x in enumerate(b) if x and x[0]=='BUILD']
job=[x for x in st if b[x][4]=='246ED360']; print(len(job), b[job[0]] if job else [b[x] for x in st[:6]])
import sys
nodes=int(b[job[0]][4],16) if job else 0
while p+16<=len(t):
    h=struct.unpack_from('<4I',t,p); d=t[p+16:p+16+h[3]]; p+=16+h[3]
    if h[0]==5: puts.append((h[2],d))
print(len(puts)); i=job[0]+1; k=0
for ea,d in puts:
    if len(d)==8 and nodes<=ea<nodes+0x40000:
        w=struct.unpack('>2I',d); s=(ea-nodes)//8
        if w[0]>>31:
            m=b[i]; i+=1; ok=int(m[2])==s and int(m[8])==(w[0]&3) and m[12]=='%04X'%(w[1]&0xffff) and m[14]=='%04X'%(w[1]>>16); k+=1
            if not ok: print(k,'program: self',s,'axis',w[0]&3,'child',(w[0]&0x7ffffffc)//8,'begins %04X ends %04X'%(w[1]>>16,w[1]&0xffff),'mine',' '.join(m)); break
