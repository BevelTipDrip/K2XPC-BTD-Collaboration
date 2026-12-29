v=open('<scratch>\\particles\\w01\\fz\\particle_vertices_fz.cpp',encoding="utf-8").read()
assert v.count('_mm256_set1_ps(0x1p-10f), _CMP_NGT_UQ)')==1, 'w too near 0 in the picture'
open('<scratch>\\particles\\w01\\fz\\particle_vertices_fz.cpp',"w",encoding="utf-8").write(v.replace('_mm256_set1_ps(0x1p-10f), _CMP_NGT_UQ)','_mm256_set1_ps(0), _CMP_LT_OQ)'))
