#include <cairo-pdf.h>
#include <poppler.h>
#include <stdio.h>

int BLOCK_SIZE = 20;
int C_VALUE = 30;
int RENDER_DPI = 200;

static inline unsigned char to_gray(unsigned char r, unsigned char g, unsigned char b) {
    return (unsigned char)(0.299*r + 0.587*g + 0.114*b);
}

void parse_args(int argc, char *argv[], const char **input, const char **output) {
    *input = NULL;
    *output = NULL;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--block") && i + 1 < argc)
            BLOCK_SIZE = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--const") && i + 1 < argc)
            C_VALUE = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--dpi") && i + 1 < argc)
            RENDER_DPI = atoi(argv[++i]);
        else if (!*input)
            *input = argv[i];
        else if (!*output)
            *output = argv[i];
    }

    if (!*input || !*output) {
        printf("Usage: pdf-bw [options] input.pdf output.pdf\n");
        printf("Options:\n");
        printf("  --block N     Adaptive block size (default 20)\n");
        printf("  --const C     Subtracted constant (default 30)\n");
        printf("  --dpi D       Render DPI (default 200)\n");
        exit(1);
    }
}

int main(int argc, char *argv[]) {

    const char *input_pdf, *output_pdf;
    parse_args(argc, argv, &input_pdf, &output_pdf);

    GFile *gf = g_file_new_for_path(input_pdf);
    char *uri = g_file_get_uri(gf);
    g_object_unref(gf);

    GError *error = NULL;
    PopplerDocument *doc = poppler_document_new_from_file(uri, NULL, &error);
    g_free(uri);

    if (!doc) {
        fprintf(stderr, "Error loading PDF: %s\n", error->message);
        return 1;
    }

    int num_pages = poppler_document_get_n_pages(doc);
    printf("Loaded PDF (%d pages)\n", num_pages);

    cairo_surface_t *pdf = cairo_pdf_surface_create(output_pdf, 1, 1);
    cairo_t *cr = cairo_create(pdf);

    double scale = RENDER_DPI / 72.0;

    for (int i = 0; i < num_pages; i++) {
        PopplerPage *page = poppler_document_get_page(doc, i);
        double w_pt, h_pt;
        poppler_page_get_size(page, &w_pt, &h_pt);

        int w = (int)(w_pt * scale);
        int h = (int)(h_pt * scale);

        cairo_pdf_surface_set_size(pdf, w, h);
        cairo_save(cr);

        cairo_surface_t *img = cairo_image_surface_create(CAIRO_FORMAT_RGB24, w, h);
        cairo_t *cr_img = cairo_create(img);

        cairo_scale(cr_img, scale, scale);
        poppler_page_render(page, cr_img);
        cairo_destroy(cr_img);

        unsigned char *data = cairo_image_surface_get_data(img);
        int stride = cairo_image_surface_get_stride(img);

        unsigned char *gray = malloc(w * h);
        for (int y = 0; y < h; y++) {
            unsigned char *row = data + y * stride;
            for (int x = 0; x < w; x++) {
                unsigned char *px = row + x * 4;
                gray[y*w + x] = to_gray(px[2], px[1], px[0]);
            }
        }

        int *II = malloc(sizeof(int) * w * h);

        for (int y = 0; y < h; y++) {
            int row_sum = 0;
            for (int x = 0; x < w; x++) {
                row_sum += gray[y*w + x];
                int above = (y > 0) ? II[(y-1)*w + x] : 0;
                II[y*w + x] = row_sum + above;
            }
        }

        int half = BLOCK_SIZE / 2;

        for (int y = 0; y < h; y++) {
            unsigned char *row = data + y * stride;

            int y0 = (y - half < 0) ? 0 : y - half;
            int y1 = (y + half >= h) ? h - 1 : y + half;

            for (int x = 0; x < w; x++) {

                int x0 = (x - half < 0) ? 0 : x - half;
                int x1 = (x + half >= w) ? w - 1 : x + half;

                int A = II[y0*w + x0];
                int B = II[y0*w + x1];
                int C = II[y1*w + x0];
                int D = II[y1*w + x1];

                int sum = D - B - C + A;
                int count = (y1 - y0 + 1) * (x1 - x0 + 1);

                int local_thresh = (sum / count) - C_VALUE;
                int pixel = gray[y*w + x];

                int bw = (pixel > local_thresh ? 255 : 0);

                unsigned char *px = row + x * 4;
                px[0] = px[1] = px[2] = bw;
            }
        }

        free(II);
        free(gray);

        cairo_surface_mark_dirty(img);
        cairo_set_source_surface(cr, img, 0, 0);
        cairo_paint(cr);

        cairo_surface_destroy(img);
        g_object_unref(page);

        cairo_show_page(cr);

        printf("\rProgress: %.1f%%", (100.0 * (i+1) / num_pages));
        fflush(stdout);
    }

    printf("\nFinished.\n");

    cairo_destroy(cr);
    cairo_surface_finish(pdf);
    cairo_surface_destroy(pdf);

    return 0;
}
