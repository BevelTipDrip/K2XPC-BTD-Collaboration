SP=r'<scratch>\particles\w01\fz\particle_vertices_fz.cpp'
v=open(SP,encoding='utf-8').read(); assert v.count('_mm256_stream_si256(')==1
v=v.replace('_mm256_stream_si256(','_mm256_store_si256('); open(SP,'w',encoding='utf-8').write(v)
