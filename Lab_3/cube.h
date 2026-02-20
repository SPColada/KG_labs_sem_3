#ifndef __CUBE_H__
#define __CUBE_H__
#include "geometry.h"
#include "tgaimage.h"
#include "our_gl.h"

const float CUBE_ALPHA = 0.3f;

struct Cube {
    Vec3f center;
    float size;
    
    Cube(Vec3f c, float s) : center(c), size(s) {}
    
    void render(TGAImage &image, float *zbuffer, Matrix &ModelView, Matrix &Projection, Matrix &Viewport) {
        float s = size / 2.0f;
        
        Vec3f vertices[8] = {
            Vec3f(-s, -s, -s), Vec3f( s, -s, -s),
            Vec3f( s,  s, -s), Vec3f(-s,  s, -s),
            Vec3f(-s, -s,  s), Vec3f( s, -s,  s),
            Vec3f( s,  s,  s), Vec3f(-s,  s,  s)
        };
        
        int faces[12][3] = {
            {0,1,2}, {0,2,3}, {5,4,7}, {5,7,6},
            {4,0,3}, {4,3,7}, {1,5,6}, {1,6,2},
            {3,2,6}, {3,6,7}, {4,5,1}, {4,1,0}
        };
        
        TGAColor blue(0, 0, 255, 255);
        int img_w = image.get_width();
        int img_h = image.get_height();
        
        for (int i = 0; i < 12; i++) {
            Vec4f screen[3];
            bool skip = false;
            
            for (int j = 0; j < 3; j++) {
                Vec3f world = vertices[faces[i][j]] + center;
                Vec4f v = Viewport * Projection * ModelView * embed<4>(world);
                
                // Пропускаем вершины за камерой или с w≈0
                if (v[3] < 1e-3f) { skip = true; break; }
                
                screen[j] = v;
            }
            if (skip) continue;
            
            // BBox с ограничением по краям изображения
            Vec2f bboxmin(img_w, img_h), bboxmax(-1, -1);
            for (int j = 0; j < 3; j++) {
                float x = screen[j][0] / screen[j][3];
                float y = screen[j][1] / screen[j][3];
                bboxmin[0] = std::max(0.f, std::min(bboxmin[0], x));
                bboxmin[1] = std::max(0.f, std::min(bboxmin[1], y));
                bboxmax[0] = std::min((float)img_w-1, std::max(bboxmax[0], x));
                bboxmax[1] = std::min((float)img_h-1, std::max(bboxmax[1], y));
            }
            
            Vec2i P;
            for (P.x = (int)bboxmin[0]; P.x <= (int)bboxmax[0]; P.x++) {
                for (P.y = (int)bboxmin[1]; P.y <= (int)bboxmax[1]; P.y++) {
                    Vec3f bc = barycentric(
                        proj<2>(screen[0]/screen[0][3]),
                        proj<2>(screen[1]/screen[1][3]),
                        proj<2>(screen[2]/screen[2][3]),
                        Vec2f(P.x, P.y)
                    );
                    if (bc.x < 0 || bc.y < 0 || bc.z < 0) continue;
                    
                    float z = screen[0][2]*bc.x + screen[1][2]*bc.y + screen[2][2]*bc.z;
                    float w = screen[0][3]*bc.x + screen[1][3]*bc.y + screen[2][3]*bc.z;
                    if (w < 1e-3f) continue;
                    
                    int frag_z = (int)(z / w);
                    int idx = P.x + P.y * img_w;
                    
                    if (zbuffer[idx] > frag_z) continue;
                    
                    // Alpha-смешивание
                    TGAColor px = image.get(P.x, P.y);
                    for (int c = 0; c < 3; c++) {
                        px[c] = (unsigned char)(px[c] * (1.f - CUBE_ALPHA) + blue[c] * CUBE_ALPHA);
                    }
                    image.set(P.x, P.y, px);
                    zbuffer[idx] = frag_z;
                }
            }
        }
    }
};

#endif