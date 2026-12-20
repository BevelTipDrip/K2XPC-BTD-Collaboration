import sys,numpy as np
t=np.fromfile(sys.argv[1],dtype='<u8')/1e6;e=t[-1];a,b=(e-44000,e-2000);q=t[(t>=a)&(t<=b)];d=np.diff(q)
print('%-10s %5.1f fps  median %.2f  95%% %.2f  99%% %.2f  longest %.1f ms  over 10 ms %4.1f%%  over 16.7 ms %4.1f%%'%(sys.argv[2],1000*len(d)/d.sum(),np.median(d),*np.percentile(d,[95,99]),d.max(),100*(d>10).mean(),100*(d>16.7).mean()))
