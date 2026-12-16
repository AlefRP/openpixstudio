#include "test.h"
#include "core/px_composite.h"
#include "editor/edit_ops.h"
#include "editor/edit_structure.h"
#include "editor/preview.h"
#include "io/px_apx.h"
#include <stdlib.h>
#include <string.h>

int g_checks = 0, g_failures = 0;
void run_test(const char *name, TestFn fn) {
    int before = g_failures; fn();
    printf("%s %s\n", before == g_failures ? "[ok]" : "[FAIL]", name);
}
static void pixel(const PxDocument *d, int x, int y, int r, int g, int b, int a) {
    PxColor8 c = px_doc_sample(d, x, y, true);
    CHECK_NEAR(c.r,r,1); CHECK_NEAR(c.g,g,1); CHECK_NEAR(c.b,b,1); CHECK_NEAR(c.a,a,1);
}
static void groups(void) {
    PxDocument *d = px_doc_new(2,2,px_rgba(0,0,255,255));
    px_doc_add_layer_with_pixels(d,px_raster_new_filled(2,2,px_rgba(255,0,0,255)),0,0,"Red");
    int group = px_doc_group_layer(d,1);
    CHECK(group==2); CHECK(px_doc_validate_structure(d));
    CHECK(px_doc_layer_depth(d,1)==1);
    d->layers[group].opacity=.5f;
    pixel(d,0,0,128,0,128,255);
    d->layers[group].visible=false;pixel(d,0,0,0,0,255,255);
    d->layers[group].visible=true;d->layers[group].opacity=1;
    d->layers[group].locked=true;
    CHECK(px_doc_layer_locked(d,1));CHECK(!px_doc_prepare_layer_edit(d,1));
    CHECK(!px_doc_reparent(d,1,0)); CHECK(!px_doc_delete_layer(d,group));
    d->layers[group].locked=false;
    int outer=px_doc_group_layer(d,group);
    CHECK(px_doc_layer_depth(d,1)==2);
    CHECK(!px_doc_reparent(d,outer,d->layers[group].id));
    CHECK(px_doc_validate_structure(d));
    int copied=px_doc_duplicate_layer(d,outer);
    CHECK(copied>=0); CHECK(d->layer_count==7);CHECK(px_doc_validate_structure(d));
    CHECK(px_doc_delete_layer(d,copied));CHECK(d->layer_count==4);
    CHECK(px_doc_ungroup(d,outer));CHECK(d->layer_count==3);
    CHECK(px_doc_ungroup(d,group));CHECK(d->layer_count==2);
    pixel(d,0,0,255,0,0,255);px_doc_free(d);
}
static void adjustments(void) {
    PxDocument *d=px_doc_new(2,1,px_rgba(20,40,60,128));
    PxRaster *original=px_raster_retain(d->layers[0].pixels);
    PxEffect fx;px_effect_init(&fx,PX_FX_INVERT);
    PxMask *m=px_mask_new(2,1);m->data[0]=255;
    px_doc_apply_selection(d,m,PX_SEL_REPLACE);
    int i=px_doc_add_adjustment(d,&fx);CHECK(i==1);
    px_doc_deselect(d);
    pixel(d,0,0,235,215,195,128);pixel(d,1,0,20,40,60,128);
    CHECK(d->layers[0].pixels==original);CHECK(original->data[0]==20);
    CHECK(!px_doc_prepare_layer_edit(d,i));
    d->layers[i].opacity=.5f;pixel(d,0,0,128,128,128,128);
    PxDocument *copy=px_doc_snapshot(d);
    CHECK(copy->layers[i].adjustment!=d->layers[i].adjustment);
    d->layers[i].adjustment->kind=PX_FX_DESATURATE;
    CHECK(copy->layers[i].adjustment->kind==PX_FX_INVERT);
    px_doc_free(copy);px_doc_free(d);px_raster_release(original);
}
static void preview_and_history(void) {
    Editor ed;editor_init(&ed,NULL);editor_new_document(&ed,2,2,px_rgba(20,40,60,255),72);
    Session *s=editor_session(&ed);int count=s->history.count;
    uint32_t next=s->doc->next_id;
    CHECK(preview_adjustment_begin(&ed,PX_FX_INVERT,false));
    CHECK(s->doc->layer_count==2);pixel(s->doc,0,0,235,215,195,255);
    preview_cancel(&ed);
    CHECK(s->history.count==count);CHECK(!session_is_modified(s));CHECK(s->doc->next_id==next);
    pixel(s->doc,0,0,20,40,60,255);
    CHECK(preview_adjustment_begin(&ed,PX_FX_BRIGHTNESS_CONTRAST,false));
    CHECK(px_effect_set(&ed.preview.fx,"brightness",25));preview_update(&ed);preview_commit(&ed);
    CHECK(s->history.count==count+1);CHECK(s->doc->layer_count==2);
    CHECK(preview_adjustment_begin(&ed,PX_FX_INVERT,true));
    preview_commit(&ed);CHECK(s->history.count==count+1); /* unchanged edit */
    CHECK(preview_adjustment_begin(&ed,PX_FX_INVERT,true));
    CHECK(px_effect_set(&ed.preview.fx,"brightness",-25));preview_update(&ed);preview_cancel(&ed);
    CHECK_NEAR(s->doc->layers[1].adjustment->v[0],25,.001);
    edit_undo(&ed);CHECK(s->doc->layer_count==1);edit_redo(&ed);CHECK(s->doc->layer_count==2);
    CHECK(edit_group(&ed,0,0));CHECK(s->doc->layers[s->doc->active].kind==PX_LAYER_GROUP);
    bool all;PxRect area;session_take_dirty(s,&area,&all);
    /* grupo + ajuste pontual: o halo da composição é 0, a área suja fica como veio */
    session_invalidate(s,px_rect(0,0,1,1));session_take_dirty(s,&area,&all);
    CHECK(!all && area.x==0 && area.y==0 && area.w==1 && area.h==1);
    editor_free(&ed);
}
static void persistence(void) {
    PxDocument *d=px_doc_new(2,2,px_rgba(20,40,60,128));
    PxEffect fx;px_effect_init(&fx,PX_FX_CURVES);
    fx.curve[0].y[0]=.1f;fx.curve[0].y[1]=.9f;
    px_doc_add_adjustment(d,&fx);px_doc_group_layer(d,1);
    uint8_t *data=NULL;size_t size=0;char err[256];
    CHECK(px_apx_encode(d,&data,&size));CHECK(data && data[4]==3);
    PxDocument *r=px_apx_decode(data,size,err,sizeof err);CHECK(r!=NULL);
    if(r) {
        CHECK(px_doc_validate_structure(r));CHECK(r->layer_count==3);
        CHECK(r->layers[1].parent_id==r->layers[2].id);
        CHECK(px_effect_equal(d->layers[1].adjustment,r->layers[1].adjustment));
        PxRaster *a=px_composite(d),*b=px_composite(r);
        CHECK(memcmp(a->data,b->data,px_raster_bytes(a))==0);
        px_raster_release(a);px_raster_release(b);px_doc_free(r);
    }
    CHECK(px_apx_decode(data,size-1,err,sizeof err)==NULL);
    /* Last group has no mask/source: its final nine bytes are id,parent,kind. */
    uint8_t saved[4];memcpy(saved,data+size-5,4);memcpy(data+size-5,data+size-9,4);
    CHECK(px_apx_decode(data,size,err,sizeof err)==NULL); /* self-parent cycle */
    memcpy(data+size-5,saved,4);free(data);
    d->layers[2].parent_id=d->layers[2].id;
    CHECK(!px_apx_encode(d,&data,&size));px_doc_free(d);
}
int main(void) {
    run_test("group isolation, hierarchy, locks, subtree duplicate/delete",groups);
    run_test("adjustment alpha, selection mask, opacity, source preservation",adjustments);
    run_test("adjustment preview cancellation, no-op, undo/redo and dirty cache",preview_and_history);
    run_test("apx v3 roundtrip, truncation and parent cycle rejection",persistence);
    printf("%d checks, %d failures\n",g_checks,g_failures);
    return g_failures ? 1 : 0;
}
