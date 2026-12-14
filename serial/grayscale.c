#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/time.h>

// Macro to get current time in seconds
#define GET_TIME(now) { \
struct timeval t; \
gettimeofday(&t, NULL); \
now = t.tv_sec + t.tv_usec/1000000.0; \
}

// Structure to represent a single pixel with RGB components
typedef struct {
    unsigned char r, g, b;
} Pixel;

// Structure to represent a PPM image
typedef struct {
    char magic_number[3];   // PPM format
    int width;              // Image width
    int height;             // Image height
    int max_color;          // Maximum color value
    Pixel *pixels;          // Array of pixels
} Image;

// Skip comments and whitespace in PPM file
void skip_comments_and_whitespace(FILE *file) {
    int ch;
    // Skip any whitespace characters
    while ((ch = fgetc(file)) != EOF && isspace(ch));
    // Skip any comments
    if (ch == '#') {
        while ((ch = fgetc(file)) != EOF && ch != '\n');
        skip_comments_and_whitespace(file);
    } else if (ch != EOF) {
        ungetc(ch, file);
    }
}

// Read a PPM image from file
int read_ppm(const char *filename, Image *image) {
    FILE *file = fopen(filename, "rb");
    if (!file) {
        fprintf(stderr, "Error: Cannot open file %s\n", filename);
        return -1;
    }

    // Read magic number
    if (fscanf(file, "%2s", image->magic_number) != 1) {
        fprintf(stderr, "Error: Not a valid PPM file\n");
        fclose(file);
        return -1;
    }

    // Verify magic number
    if (strcmp(image->magic_number, "P3") != 0 && strcmp(image->magic_number, "P6") != 0) {
        fprintf(stderr, "Error: Not a P3 or P6 PPM file\n");
        fclose(file);
        return -1;
    }

    skip_comments_and_whitespace(file);

    // Read image width
    if (fscanf(file, "%d", &image->width) != 1) {
        fprintf(stderr, "Error: Cannot read image width\n");
        fclose(file);
        return -1;
    }

    skip_comments_and_whitespace(file);

    // Read image height
    if (fscanf(file, "%d", &image->height) != 1) {
        fprintf(stderr, "Error: Cannot read image height\n");
        fclose(file);
        return -1;
    }

    skip_comments_and_whitespace(file);

    // Read maximum color value
    if (fscanf(file, "%d", &image->max_color) != 1) {
        fprintf(stderr, "Error: Cannot read max color value\n");
        fclose(file);
        return -1;
    }

    // Skip the single whitespace character after max_color
    fgetc(file);

    // Allocate memory for all the pixels
    size_t num_pixels = (size_t)image->width * image->height;
    image->pixels = (Pixel*)malloc(num_pixels * sizeof(Pixel));
    if (!image->pixels) {
        fprintf(stderr, "Error: Memory allocation failed\n");
        fclose(file);
        return -1;
    }

    // Read pixel data based on PPM format
    if (strcmp(image->magic_number, "P6") == 0) {
        // Read the entire pixel array in one fread operation
        if (fread(image->pixels, sizeof(Pixel), num_pixels, file) != num_pixels) {
            fprintf(stderr, "Error: Failed to read pixel data for P6 file.\n");
            free(image->pixels);
            fclose(file);
            return -1;
        }
    } else {
        for (size_t i = 0; i < num_pixels; i++) {
            int r, g, b;
            // Read each pixel component individually using fscanf
            if (fscanf(file, "%d %d %d", &r, &g, &b) != 3) {
                fprintf(stderr, "Error: Cannot read pixel data at index %zu\n", i);
                free(image->pixels);
                fclose(file);
                return -1;
            }
            // Convert the data type integer to unsigned char
            image->pixels[i].r = (unsigned char)r;
            image->pixels[i].g = (unsigned char)g;
            image->pixels[i].b = (unsigned char)b;
        }
    }
    // Close the file
    fclose(file);
    return 0;
}

// Convert RGB image to grayscale using average method
void rgb_to_grayscale(Image *image) {
    size_t num_pixels = (size_t)image->width * image->height;
    for (size_t i = 0; i < num_pixels; i++) {
        Pixel *pixel = &image->pixels[i];
        // Calculate grayscale value as average of R, G, B
        unsigned char gray = (unsigned char)(((unsigned int)pixel->r + pixel->g + pixel->b) / 3);
        pixel->r = pixel->g = pixel->b = gray;
    }
}

// Write a grayscale PPM image
int write_ppm(const char *filename, const Image *image) {
    FILE *file = fopen(filename, "wb");
    if (!file) {
        fprintf(stderr, "Error: Cannot create file %s\n", filename);
        return -1;
    }

    // Write PPM header
    fprintf(file, "%s\n", image->magic_number);
    fprintf(file, "%d %d\n", image->width, image->height);
    fprintf(file, "%d\n", image->max_color);

    size_t num_pixels = (size_t)image->width * image->height;

    // Write pixel data based on PPM format
    if (strcmp(image->magic_number, "P6") == 0) {
        if (fwrite(image->pixels, sizeof(Pixel), num_pixels, file) != num_pixels) {
            fprintf(stderr, "Error: Failed to write pixel data for P6 file.\n");
            fclose(file);
            return -1;
        }
    } else {
        for (size_t i = 0; i < num_pixels; i++) {
            fprintf(file, "%d %d %d ",
                    image->pixels[i].r,
                    image->pixels[i].g,
                    image->pixels[i].b);
            // Add newline after each row
            if ((i + 1) % image->width == 0) {
                fprintf(file, "\n");
            }
        }
    }

    fclose(file);
    return 0;
}

// Free allocated memory for image pixel data
void free_image(Image *image) {
    if (image->pixels) {
        free(image->pixels);
        image->pixels = NULL;
    }
}

int main() {
    Image image = {0};

    // Read input PPM image
    if (read_ppm("im.ppm", &image) != 0) {
        fprintf(stderr, "Failed to read input image 'im.ppm'.\n");
        return 1;
    }

    double convert_start_time, convert_end_time;
    GET_TIME(convert_start_time);
    // Convert to grayscale
    rgb_to_grayscale(&image);
    GET_TIME(convert_end_time);
    printf("Running time of rbg_to_grayscale:%e seconds\n", convert_end_time - convert_start_time);

    // Write output grayscale PPM image
    if (write_ppm("im-gray.ppm", &image) != 0) {
        fprintf(stderr, "Failed to write output image 'im-gray.ppm'.\n");
        free_image(&image);
        return 1;
    }
    printf("Successfully created grayscale image: im-gray.ppm\n");
    // Free allocated memory
    free_image(&image);
    return 0;
}