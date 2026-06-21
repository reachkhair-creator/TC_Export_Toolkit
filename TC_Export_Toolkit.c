/*
 * TC_Export_Toolkit.c
 *
 * Teamcenter ITK Utility: Multi-Format Dataset Exporter
 * Exports Teamcenter Datasets to PDF, DXF, STEP, and JT formats.
 *
 * Compatible with: Teamcenter 2312 / 2412, TC SDK 13.x
 * Build env:       $TC_ROOT/sample or custom ITK project
 *
 * FOR EDUCATIONAL USE — Requires valid Teamcenter license and SDK.
 *
 * Author : Syed (PLM/Teamcenter Architect)
 * Version: 1.0.0
 *
 * Usage:
 *   ./TC_Export_Toolkit <DatasetUID> <Formats_CSV> <OutputPath>
 *   Example:
 *   ./TC_Export_Toolkit AABBCCDD1122 "PDF,DXF,STEP,JT" /exports/out
 */

/* =========================================================
 * Standard + Teamcenter SDK Headers
 * ========================================================= */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdarg.h>

/* Teamcenter Core */
#include <tccore/aom.h>
#include <tccore/aom_prop.h>
#include <tccore/item.h>
#include <tccore/tc_msg.h>

/* ITK Framework */
#include <itk/itk_error.h>
#include <itk/mem.h>

/* Dataset / AE APIs */
#include <ae/ae.h>
#include <ae/dataset.h>
#include <ae/nxsm.h>

/* Visualization / JT */
#include <vis/vis.h>

/* NX/UG Integration (STEP export) */
/* #include <ug/ug.h> */         /* Uncomment when NX ITK libs are linked  */
/* #include <uf_retiring.h> */   /* Legacy UF support if needed             */

/* Plotting / CGM */
#include <plotting/cgmplot.h>    /* CGM_plot_file — adjust path per install */

/* =========================================================
 * Constants & Macros
 * ========================================================= */
#define MAX_PATH_LEN     1024
#define MAX_FORMAT_LEN   64
#define MAX_FORMATS      8
#define MAX_UID_LEN      64
#define LOG_PREFIX       "[TC_EXPORT]"

/* ITK error-check helper: logs and jumps to cleanup on failure */
#define ITK_CHECK(call, label) \
    do { \
        ifail = (call); \
        if (ifail != ITK_ok) { \
            char _emsg[512]; \
            EMH_get_error_string(NULLTAG, ifail, _emsg); \
            tc_log(LOG_PREFIX " ERROR %d: %s | at %s:%d\n", \
                   ifail, _emsg, __FILE__, __LINE__); \
            goto label; \
        } \
    } while(0)

/* Allocate a zero-filled string via MEM_alloc (TC memory manager) */
#define TC_ALLOC_STR(ptr, size) \
    (ptr) = (char *)MEM_alloc((size)); \
    if (!(ptr)) { tc_log(LOG_PREFIX " FATAL: MEM_alloc failed\n"); return ITK_err; } \
    memset((ptr), 0, (size));

/* =========================================================
 * Logging Helper
 * ========================================================= */
static void tc_log(const char *fmt, ...)
{
    va_list args;
    time_t  now  = time(NULL);
    char    ts[32];
    struct tm *tinfo = localtime(&now);

    strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", tinfo);
    fprintf(stdout, "[%s] ", ts);

    va_start(args, fmt);
    vfprintf(stdout, fmt, args);
    va_end(args);
    fflush(stdout);

    /* Mirror to TC syslog */
    va_start(args, fmt);
    TC_write_syslog(fmt, args);
    va_end(args);
}

/* =========================================================
 * Helper: Build output file path
 *   <OutputDir>/<PartNum>_<Rev>_<Format>.<ext>
 * ========================================================= */
static int build_output_path(
    const char *out_dir,
    const char *part_num,
    const char *rev,
    const char *format_label,
    const char *ext,
    char       *result,
    int         result_size)
{
    int n = snprintf(result, result_size,
                     "%s/%s_%s_%s.%s",
                     out_dir, part_num, rev, format_label, ext);
    if (n < 0 || n >= result_size) {
        tc_log(LOG_PREFIX " build_output_path: path truncated\n");
        return ITK_err;
    }
    return ITK_ok;
}

/* =========================================================
 * EXPORT FUNCTION 1 — PDF
 * ========================================================= */
static int export_pdf(
    tag_t       dataset_tag,
    const char *part_num,
    const char *rev,
    const char *out_dir)
{
    int   ifail      = ITK_ok;
    char *src_file   = NULL;
    char  out_path[MAX_PATH_LEN];
    char  cmd[MAX_PATH_LEN * 2];
    int   n_refs     = 0;
    char **ref_names = NULL;
    tag_t *ref_tags  = NULL;
    int   i;
    logical is_drawing = FALSE;
    char *ds_type    = NULL;

    tc_log(LOG_PREFIX " [PDF] Starting export for %s Rev %s\n", part_num, rev);

    ITK_CHECK(AE_ask_dataset_type(dataset_tag, &ds_type), pdf_cleanup);

    if (strstr(ds_type, "Drawing")   != NULL ||
        strstr(ds_type, "UGMASTER")  != NULL ||
        strstr(ds_type, "CGM")       != NULL ||
        strstr(ds_type, "UGPART")    != NULL)
    {
        is_drawing = TRUE;
    }

    if (!is_drawing) {
        tc_log(LOG_PREFIX " [PDF] Dataset type '%s' not a drawing — PDF skip.\n",
               ds_type ? ds_type : "UNKNOWN");
        ifail = ITK_ok;
        goto pdf_cleanup;
    }

    ITK_CHECK(
        AE_ask_all_dataset_named_refs(dataset_tag, &n_refs, &ref_names, &ref_tags),
        pdf_cleanup
    );

    if (n_refs == 0) {
        tc_log(LOG_PREFIX " [PDF] No named refs found on dataset.\n");
        goto pdf_cleanup;
    }

    for (i = 0; i < n_refs; i++) {
        char *file_path = NULL;
        ifail = AE_ask_dataset_file(ref_tags[i], &file_path);
        if (ifail == ITK_ok && file_path && strlen(file_path) > 0) {
            TC_ALLOC_STR(src_file, MAX_PATH_LEN);
            strncpy(src_file, file_path, MAX_PATH_LEN - 1);
            MEM_free(file_path);
            tc_log(LOG_PREFIX " [PDF] Source file: %s\n", src_file);
            break;
        }
        if (file_path) MEM_free(file_path);
    }

    if (!src_file || strlen(src_file) == 0) {
        tc_log(LOG_PREFIX " [PDF] Could not resolve file path from named refs.\n");
        ifail = ITK_err;
        goto pdf_cleanup;
    }

    ITK_CHECK(
        build_output_path(out_dir, part_num, rev, "PDF", "pdf", out_path, MAX_PATH_LEN),
        pdf_cleanup
    );

    ifail = CGM_plot_file(src_file, out_path, "PDF");
    if (ifail != ITK_ok) {
        tc_log(LOG_PREFIX " [PDF] CGM_plot_file failed (%d), trying tcplot...\n", ifail);
        snprintf(cmd, sizeof(cmd),
                 "tcplot -format PDF -input \"%s\" -output \"%s\" 2>&1",
                 src_file, out_path);
        int ret = system(cmd);
        if (ret != 0) {
            tc_log(LOG_PREFIX " [PDF] tcplot also failed (exit %d).\n", ret);
            ifail = ITK_err;
            goto pdf_cleanup;
        }
        ifail = ITK_ok;
    }

    tc_log(LOG_PREFIX " [PDF] Generated: %s\n", out_path);

pdf_cleanup:
    if (src_file)   MEM_free(src_file);
    if (ds_type)    MEM_free(ds_type);
    if (ref_names) {
        for (i = 0; i < n_refs; i++) MEM_free(ref_names[i]);
        MEM_free(ref_names);
    }
    if (ref_tags)   MEM_free(ref_tags);
    return ifail;
}

/* =========================================================
 * EXPORT FUNCTION 2 — DXF
 * ========================================================= */
static int export_dxf(
    tag_t       dataset_tag,
    const char *part_num,
    const char *rev,
    const char *out_dir)
{
    int   ifail      = ITK_ok;
    char *src_file   = NULL;
    char *ds_type    = NULL;
    char  out_path[MAX_PATH_LEN];
    char  cmd[MAX_PATH_LEN * 2];
    int   n_refs = 0;
    char **ref_names = NULL;
    tag_t *ref_tags  = NULL;
    int   i;
    logical is_dwg = FALSE, is_dxf = FALSE;

    tc_log(LOG_PREFIX " [DXF] Starting export for %s Rev %s\n", part_num, rev);

    ITK_CHECK(AE_ask_dataset_type(dataset_tag, &ds_type), dxf_cleanup);

    if (strstr(ds_type, "DWG") != NULL) is_dwg = TRUE;
    if (strstr(ds_type, "DXF") != NULL) is_dxf = TRUE;

    if (!is_dwg && !is_dxf) {
        tc_log(LOG_PREFIX " [DXF] Dataset type '%s' not DWG/DXF — skip.\n",
               ds_type ? ds_type : "UNKNOWN");
        goto dxf_cleanup;
    }

    ITK_CHECK(
        AE_ask_all_dataset_named_refs(dataset_tag, &n_refs, &ref_names, &ref_tags),
        dxf_cleanup
    );

    for (i = 0; i < n_refs; i++) {
        char *fp = NULL;
        if (AE_ask_dataset_file(ref_tags[i], &fp) == ITK_ok && fp) {
            TC_ALLOC_STR(src_file, MAX_PATH_LEN);
            strncpy(src_file, fp, MAX_PATH_LEN - 1);
            MEM_free(fp);
            break;
        }
        if (fp) MEM_free(fp);
    }

    if (!src_file) {
        tc_log(LOG_PREFIX " [DXF] Could not resolve source file.\n");
        ifail = ITK_err;
        goto dxf_cleanup;
    }

    ITK_CHECK(
        build_output_path(out_dir, part_num, rev, "DXF", "dxf", out_path, MAX_PATH_LEN),
        dxf_cleanup
    );

    if (is_dxf) {
        snprintf(cmd, sizeof(cmd), "cp \"%s\" \"%s\"", src_file, out_path);
        int ret = system(cmd);
        if (ret != 0) {
            tc_log(LOG_PREFIX " [DXF] File copy failed.\n");
            ifail = ITK_err;
            goto dxf_cleanup;
        }
    } else {
        snprintf(cmd, sizeof(cmd),
                 "$TC_ROOT/tcbin/tcconverter "
                 "-input \"%s\" -output \"%s\" "
                 "-from DWG -to DXF -version R2018 2>&1",
                 src_file, out_path);

        tc_log(LOG_PREFIX " [DXF] Running: %s\n", cmd);
        int ret = system(cmd);
        if (ret != 0) {
            tc_log(LOG_PREFIX " [DXF] tcconverter failed (exit %d).\n", ret);
            ifail = ITK_err;
            goto dxf_cleanup;
        }
    }

    tc_log(LOG_PREFIX " [DXF] Generated: %s\n", out_path);

dxf_cleanup:
    if (src_file)  MEM_free(src_file);
    if (ds_type)   MEM_free(ds_type);
    if (ref_names) {
        for (i = 0; i < n_refs; i++) MEM_free(ref_names[i]);
        MEM_free(ref_names);
    }
    if (ref_tags)  MEM_free(ref_tags);
    return ifail;
}

/* =========================================================
 * EXPORT FUNCTION 3 — STEP AP242
 * ========================================================= */
static int export_step(
    tag_t       dataset_tag,
    const char *part_num,
    const char *rev,
    const char *out_dir)
{
    int   ifail    = ITK_ok;
    char *ds_type  = NULL;
    char *ds_uid   = NULL;
    char  out_path[MAX_PATH_LEN];
    char  cmd[MAX_PATH_LEN * 2];

    tc_log(LOG_PREFIX " [STEP] Starting export for %s Rev %s\n", part_num, rev);

    ITK_CHECK(AE_ask_dataset_type(dataset_tag, &ds_type), step_cleanup);

    if (strstr(ds_type, "UGMASTER") == NULL &&
        strstr(ds_type, "NX")       == NULL &&
        strstr(ds_type, "ugpart")   == NULL)
    {
        tc_log(LOG_PREFIX " [STEP] Type '%s' not NX 3D — skip STEP.\n",
               ds_type ? ds_type : "UNKNOWN");
        goto step_cleanup;
    }

    TC_ALLOC_STR(ds_uid, MAX_UID_LEN);
    ITK_CHECK(ITK_ask_tag_uid(dataset_tag, ds_uid), step_cleanup);

    ITK_CHECK(
        build_output_path(out_dir, part_num, rev, "STEP", "stp", out_path, MAX_PATH_LEN),
        step_cleanup
    );

    snprintf(cmd, sizeof(cmd),
             "\"%s/nxmanager\" "
             "-batch -pim yes "
             "-uid \"%s\" "
             "-step_export -step_ap AP242 "
             "-out \"%s\" 2>&1",
             getenv("UGII_BASE_DIR") ? getenv("UGII_BASE_DIR") : "$UGII_BASE_DIR",
             ds_uid,
             out_path);

    tc_log(LOG_PREFIX " [STEP] Invoking NX managed batch...\n");
    int ret = system(cmd);
    if (ret != 0) {
        tc_log(LOG_PREFIX " [STEP] nxmanager STEP export failed (exit %d).\n", ret);
        ifail = ITK_err;
        goto step_cleanup;
    }

    tc_log(LOG_PREFIX " [STEP] Generated: %s\n", out_path);

step_cleanup:
    if (ds_type) MEM_free(ds_type);
    if (ds_uid)  MEM_free(ds_uid);
    return ifail;
}

/* =========================================================
 * EXPORT FUNCTION 4 — JT Visualization
 * ========================================================= */
static int export_jt(
    tag_t       dataset_tag,
    const char *part_num,
    const char *rev,
    const char *out_dir)
{
    int   ifail      = ITK_ok;
    int   n_refs     = 0;
    char **ref_names = NULL;
    tag_t *ref_tags  = NULL;
    char *ds_type    = NULL;
    char *jt_src     = NULL;
    char  out_path[MAX_PATH_LEN];
    char  cmd[MAX_PATH_LEN * 2];
    int   i;
    logical found_jt = FALSE;

    tc_log(LOG_PREFIX " [JT] Starting export for %s Rev %s\n", part_num, rev);

    ITK_CHECK(AE_ask_dataset_type(dataset_tag, &ds_type), jt_cleanup);

    ITK_CHECK(
        AE_ask_all_dataset_named_refs(dataset_tag, &n_refs, &ref_names, &ref_tags),
        jt_cleanup
    );

    for (i = 0; i < n_refs; i++) {
        if (ref_names[i] &&
            (strstr(ref_names[i], "JT")       != NULL ||
             strstr(ref_names[i], "JTTOC")    != NULL ||
             strstr(ref_names[i], "VisSessn") != NULL))
        {
            char *fp = NULL;
            if (AE_ask_dataset_file(ref_tags[i], &fp) == ITK_ok && fp) {
                TC_ALLOC_STR(jt_src, MAX_PATH_LEN);
                strncpy(jt_src, fp, MAX_PATH_LEN - 1);
                MEM_free(fp);
                found_jt = TRUE;
                tc_log(LOG_PREFIX " [JT] Found existing JT ref: %s\n", jt_src);
                break;
            }
            if (fp) MEM_free(fp);
        }
    }

    ITK_CHECK(
        build_output_path(out_dir, part_num, rev, "JT", "jt", out_path, MAX_PATH_LEN),
        jt_cleanup
    );

    if (found_jt && jt_src) {
        snprintf(cmd, sizeof(cmd), "cp \"%s\" \"%s\"", jt_src, out_path);
        int ret = system(cmd);
        if (ret != 0) {
            tc_log(LOG_PREFIX " [JT] JT copy failed.\n");
            ifail = ITK_err;
            goto jt_cleanup;
        }
    } else {
        char ds_uid[MAX_UID_LEN] = {0};
        ITK_CHECK(ITK_ask_tag_uid(dataset_tag, ds_uid), jt_cleanup);

        snprintf(cmd, sizeof(cmd),
                 "$TC_ROOT/tcbin/vis_trans "
                 "-u \"%s\" -f JT -lod -o \"%s\" 2>&1",
                 ds_uid, out_dir);

        tc_log(LOG_PREFIX " [JT] Invoking vis_trans...\n");
        int ret = system(cmd);
        if (ret != 0) {
            tc_log(LOG_PREFIX " [JT] vis_trans failed (exit %d).\n", ret);
            ifail = ITK_err;
            goto jt_cleanup;
        }
    }

    tc_log(LOG_PREFIX " [JT] Generated: %s\n", out_path);

jt_cleanup:
    if (jt_src)    MEM_free(jt_src);
    if (ds_type)   MEM_free(ds_type);
    if (ref_names) {
        for (i = 0; i < n_refs; i++) MEM_free(ref_names[i]);
        MEM_free(ref_names);
    }
    if (ref_tags)  MEM_free(ref_tags);
    return ifail;
}

/* =========================================================
 * Helper: Parse comma-separated format string
 * ========================================================= */
static int parse_formats(
    const char *fmt_csv,
    char        formats[MAX_FORMATS][MAX_FORMAT_LEN],
    int        *count)
{
    char buf[256];
    char *tok, *saveptr;
    *count = 0;

    if (!fmt_csv || strlen(fmt_csv) == 0) return ITK_err;

    strncpy(buf, fmt_csv, sizeof(buf) - 1);
    tok = strtok_r(buf, ",", &saveptr);
    while (tok && *count < MAX_FORMATS) {
        while (*tok == ' ') tok++;
        strncpy(formats[*count], tok, MAX_FORMAT_LEN - 1);
        (*count)++;
        tok = strtok_r(NULL, ",", &saveptr);
    }
    return ITK_ok;
}

/* =========================================================
 * MAIN
 * ========================================================= */
int ITK_user_main(int argc, char **argv)
{
    int   ifail       = ITK_ok;
    int   rc          = 0;
    tag_t dataset_tag = NULLTAG;

    char *ds_uid    = NULL;
    char *fmt_csv   = NULL;
    char *out_dir   = NULL;
    char *part_num  = NULL;
    char *rev       = NULL;

    char  formats[MAX_FORMATS][MAX_FORMAT_LEN];
    int   fmt_count = 0;
    int   ok_count  = 0;
    int   fail_count= 0;
    int   i;

    if (argc < 4) {
        fprintf(stderr,
            "Usage: %s <DatasetUID> <Formats_CSV> <OutputPath>\n"
            "  Example: %s AABBCCDD1122 \"PDF,DXF,STEP,JT\" /exports/output\n",
            argv[0], argv[0]);
        return 2;
    }

    ds_uid  = argv[1];
    fmt_csv = argv[2];
    out_dir = argv[3];

    tc_log(LOG_PREFIX " ====== TC_Export_Toolkit v1.0.0 ======\n");
    tc_log(LOG_PREFIX " Dataset UID : %s\n", ds_uid);
    tc_log(LOG_PREFIX " Formats     : %s\n", fmt_csv);
    tc_log(LOG_PREFIX " Output Dir  : %s\n", out_dir);

    ITK_CHECK(ITK_auto_login(), main_cleanup);
    tc_log(LOG_PREFIX " TC login OK\n");

    ITK_CHECK(ITK_string_to_tag(ds_uid, &dataset_tag), main_cleanup);

    if (dataset_tag == NULLTAG) {
        tc_log(LOG_PREFIX " ERROR: Dataset UID '%s' not found.\n", ds_uid);
        ifail = ITK_err;
        goto main_cleanup;
    }

    ITK_CHECK(AOM_load(dataset_tag), main_cleanup);
    tc_log(LOG_PREFIX " Dataset loaded OK\n");

    TC_ALLOC_STR(part_num, MAX_PATH_LEN);
    TC_ALLOC_STR(rev, 16);

    {
        tag_t owner_tag = NULLTAG;
        char *tmp_id    = NULL;
        char *tmp_rev   = NULL;

        if (AE_ask_dataset_rev(dataset_tag, &owner_tag) == ITK_ok &&
            owner_tag != NULLTAG)
        {
            AOM_ask_value_string(owner_tag, "item_id",    &tmp_id);
            AOM_ask_value_string(owner_tag, "current_id", &tmp_rev);

            if (tmp_id)  { strncpy(part_num, tmp_id,  MAX_PATH_LEN - 1); MEM_free(tmp_id); }
            if (tmp_rev) { strncpy(rev, tmp_rev, 15);                     MEM_free(tmp_rev); }
        }

        if (strlen(part_num) == 0) strncpy(part_num, ds_uid, 12);
        if (strlen(rev)      == 0) strncpy(rev, "A", 2);
    }

    tc_log(LOG_PREFIX " Part: %s  Rev: %s\n", part_num, rev);

    ITK_CHECK(parse_formats(fmt_csv, formats, &fmt_count), main_cleanup);
    tc_log(LOG_PREFIX " %d format(s) requested\n", fmt_count);

    for (i = 0; i < fmt_count; i++) {
        int exp_rc = ITK_ok;

        tc_log(LOG_PREFIX " --- Processing format: %s ---\n", formats[i]);

        if      (strcmp(formats[i], "PDF")  == 0) exp_rc = export_pdf (dataset_tag, part_num, rev, out_dir);
        else if (strcmp(formats[i], "DXF")  == 0) exp_rc = export_dxf (dataset_tag, part_num, rev, out_dir);
        else if (strcmp(formats[i], "STEP") == 0) exp_rc = export_step(dataset_tag, part_num, rev, out_dir);
        else if (strcmp(formats[i], "JT")   == 0) exp_rc = export_jt  (dataset_tag, part_num, rev, out_dir);
        else {
            tc_log(LOG_PREFIX " Unknown format '%s' — skip.\n", formats[i]);
            continue;
        }

        if (exp_rc == ITK_ok) {
            tc_log(LOG_PREFIX " [%s] Export successful\n", formats[i]);
            ok_count++;
        } else {
            tc_log(LOG_PREFIX " [%s] Export FAILED (code %d) — continuing...\n", formats[i], exp_rc);
            fail_count++;
        }
    }

    tc_log(LOG_PREFIX " ====== Export Summary ======\n");
    tc_log(LOG_PREFIX " Success : %d / %d\n", ok_count,   fmt_count);
    tc_log(LOG_PREFIX " Failed  : %d / %d\n", fail_count, fmt_count);

    if      (fail_count == 0) rc = 0;
    else if (ok_count   >  0) rc = 1;
    else                      rc = 2;

main_cleanup:
    if (part_num)              MEM_free(part_num);
    if (rev)                   MEM_free(rev);
    if (dataset_tag != NULLTAG) AOM_unload(dataset_tag);

    ITK_auto_logout();
    tc_log(LOG_PREFIX " Session closed. Exit code: %d\n", rc);
    return rc;
}
