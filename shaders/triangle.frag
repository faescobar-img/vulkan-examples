#version 450

layout(location = 0) in vec3 fragmentColor;
layout(location = 1) flat in int primitiveId;
layout(location = 2) in vec2 trianglePosition;
layout(location = 0) out vec4 outputColor;

layout(push_constant) uniform MultisampleInfo {
    int sampleCount;
    int frag_x;
    int frag_y;
    int coverageMethod;
    int startIterValue;
} multisampleInfo;

bool insideRect(vec2 point, vec2 lower, vec2 upper) {
    return all(greaterThanEqual(point, lower)) && all(lessThanEqual(point, upper));
}

bool digitGlyph(vec2 uv, int digit) {
    bool top = insideRect(uv, vec2(0.24, 0.84), vec2(0.76, 0.96));
    bool upperRight = insideRect(uv, vec2(0.80, 0.54), vec2(0.94, 0.84));
    bool lowerRight = insideRect(uv, vec2(0.80, 0.16), vec2(0.94, 0.46));
    bool bottom = insideRect(uv, vec2(0.24, 0.04), vec2(0.76, 0.16));
    bool lowerLeft = insideRect(uv, vec2(0.06, 0.16), vec2(0.20, 0.46));
    bool upperLeft = insideRect(uv, vec2(0.06, 0.54), vec2(0.20, 0.84));
    bool middle = insideRect(uv, vec2(0.24, 0.44), vec2(0.76, 0.56));

    if (digit == 0) return top || upperRight || lowerRight || bottom || lowerLeft || upperLeft;
    if (digit == 1) return upperRight || lowerRight;
    if (digit == 2) return top || upperRight || middle || lowerLeft || bottom;
    if (digit == 3) return top || upperRight || middle || lowerRight || bottom;
    if (digit == 4) return upperLeft || upperRight || middle || lowerRight;
    if (digit == 5) return top || upperLeft || middle || lowerRight || bottom;
    if (digit == 6) return top || upperLeft || middle || lowerRight || lowerLeft || bottom;
    if (digit == 7) return top || upperRight || lowerRight;
    if (digit == 8) return top || upperRight || lowerRight || bottom || lowerLeft || upperLeft || middle;
    return top || upperRight || lowerRight || bottom || upperLeft || middle;
}

bool valueGlyph(vec2 uv, int value) {
    if (value < 10) return digitGlyph(uv, value);

    if (value < 100) {
        if (uv.x < 0.5) {
            return digitGlyph(vec2(uv.x * 2.0, uv.y), value / 10);
        }
        return digitGlyph(vec2((uv.x - 0.5) * 2.0, uv.y), value % 10);
    }

    float position = min(uv.x * 3.0, 2.9999);
    int place = int(position);
    int digit = place == 0 ? value / 100
              : place == 1 ? (value / 10) % 10
                           : value % 10;
    return digitGlyph(vec2(fract(position), uv.y), digit);
}

/*
    This function takes the pixel_id in a fragment, and re-assigns 
    it. This is used so that when FSR > 1x1, more pixels and/or 
    fragments are covered at each step.
*/
int get_decoded_pixel_id(int pixel_id, int frag_x, int frag_y, int frag_parity){
    
    /* Cases: 2x1 and 4x1 */
    if ((frag_x == 2 || frag_x == 4) && frag_y == 1){
        // Bottom fragments start on pixel 1:
        if (frag_parity >= 2 ){
            return (pixel_id+1) % 2;
        }
        return pixel_id % 2;
    }
    
    /* Cases: 1x2 and 1x4 */
    if ( frag_x == 1 && (frag_y == 2 || frag_y == 4) ){
        // Left fragments start on pixel 1:
        if ( (frag_parity & 1) == 1 ){
            return (pixel_id+1) % 2;
        }
        return pixel_id % 2;
    }

    /* 2x2 is a special case. */
    if (frag_x == 2 && frag_y == 2){
        switch(pixel_id){
            case 0: return 0;
            case 1: return 2;
            case 2: return 3;
            default: return 1;
        }
    }
    
    /* 2x4 is a special case. */
    if (frag_x == 2 && frag_y == 4){
        switch(pixel_id){
            case 0: return 0;
            case 1: return 2;
            case 2: return 3;
            case 3: return 1;
            case 4: return 0;
            case 5: return 2;
            case 6: return 3;
            default: return 1;
        }
    }
    
    /* Default case assignments */
    int id_mod8 = pixel_id % 8;
    switch(id_mod8){
        case 0: return 0;
        case 1: return 2;
        case 2: return 0;
        case 3: return 2;
        case 4: return 3;
        case 5: return 1;
        case 6: return 3;
        default: return 1;
    }
}

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    int parity = (pixel.x & 1) | ((pixel.y & 1) << 1);
    
    // Compute if the fragment is in the top-left, top-right, bottom-left, 
    // or bottom-right of fragment block:
    int frag_parity = int(pixel.x/multisampleInfo.frag_x) & 1 | ((int(pixel.y/multisampleInfo.frag_y) & 1) << 1);
    
    // Total samples per fragment:
    int samplesPerFragment = multisampleInfo.sampleCount * multisampleInfo.frag_x * multisampleInfo.frag_y;

    // Total pixels per fragment:
    int pixelsPerFragment = multisampleInfo.frag_x * multisampleInfo.frag_y;
    
    // Pixel ID in fragment:
    int pixelInFragX = pixel.x % multisampleInfo.frag_x;
    int pixelInFragY = pixel.y % multisampleInfo.frag_y;
    int pixelId = pixelInFragX + pixelInFragY * multisampleInfo.frag_x;

    // Assign colour
    vec3 color = fragmentColor;
    
    // Compute index from alpha value (primID/16):
    //float alphavalue = float(primitiveId+1+multisampleInfo.startIterValue) / 16;
    //int a2c_x = int(alphavalue * 255.0) / (32/multisampleInfo.sampleCount);
    
    float alphavalue = float(primitiveId+1+multisampleInfo.startIterValue);
    int a2c_x = int((alphavalue * 255.0) / 128);
    
    // Read rasterizer sample mask:
    int sampleMask = gl_SampleMaskIn[0];

    int updatedPixelsPerFragment = 1;
    int updatedFragments = 1;
    int updatedPixelsInFragBlock = 1;
    int newPixId = 0;
    int start_value = 1;

    if (multisampleInfo.coverageMethod > 0) {

        // Decode pixel Id
        newPixId = get_decoded_pixel_id(pixelId, multisampleInfo.frag_x, multisampleInfo.frag_y, frag_parity);

        if (multisampleInfo.frag_x == 1 && multisampleInfo.frag_y == 1){
            // Modify coverage based on alpha value:
            if (frag_parity == 1){
                start_value = 5;
            } else if (frag_parity == 2){
                start_value = 7;
            } else if (frag_parity == 3){
                start_value = 3;
            }
        }
        else{
            // This method updates (at least) 1 pixel in 2 fragments at every step.
            updatedPixelsPerFragment = 1;
            updatedFragments = 2;
       
            // 2x1 and 4x1: Set start value for bottom fragments so they activate second.
            if ( (multisampleInfo.frag_x == 2 || multisampleInfo.frag_x == 4) && multisampleInfo.frag_y == 1){
                if (frag_parity >= 2){
                    start_value = 3;
                }
                if (multisampleInfo.frag_x == 4){
                    updatedPixelsPerFragment = 2;
                    updatedFragments = 2;
                }
            }

            // 1x2 and 1x4: Set start value for left fragments so they activate second.
            else if ( (multisampleInfo.frag_y == 2 || multisampleInfo.frag_y == 4) && multisampleInfo.frag_x == 1){
                if ((frag_parity & 1) == 1){
                    start_value = 3;
                }
                if (multisampleInfo.frag_y == 4){
                    updatedPixelsPerFragment = 2;
                    updatedFragments = 2;
                }

                // When newPixId = 1, need to swap fragments so that it matches
                // the pattern in all other cases:
                if (newPixId == 1){
                    if ((frag_parity & 1) == 1 )
                        start_value = 1;
                    else
                        start_value = 3;
                }
            }

            else{
                // In 2x2, 2x4, 4x2 and 4x4, all fragments are updated at every step.
                updatedFragments = 4;
            
                // PixelsPerFragment updated depend on fragment size.
                updatedPixelsPerFragment = int(pixelsPerFragment / 4);
            }
        }

        // Update constants:
        samplesPerFragment = samplesPerFragment / updatedPixelsPerFragment;
        updatedPixelsInFragBlock = updatedFragments * updatedPixelsPerFragment;
    }

    else{
        updatedFragments = 1;
        newPixId = pixelId;
        updatedPixelsInFragBlock = updatedFragments * updatedPixelsPerFragment;

        // Modify coverage based on alpha value:
        if (frag_parity == 1){
            start_value = 5;
        } else if (frag_parity == 2){
            start_value = 7;
        } else if (frag_parity == 3){
            start_value = 3;
        }
    }

    // Compute coverage:
    int cov_mask = 0;

    // Compute offset to hit next pixel within a fragment. The base jump is 8 
    // units (4 fragments * 2 units-per-step), but it decreases if more than 1 
    // fragment is updated at each step.
    int pixelCorrect = int(8/updatedFragments) * newPixId;

    for(int i=0; i<samplesPerFragment;i++){

        // Get sample index for this pixel.
        int sample_idx = int(i / int(pixelsPerFragment / updatedPixelsPerFragment) );
        
        // If FSR > 1x1, check if the sample is inside this pixel
        bool thisPixel = true;
        if (pixelsPerFragment > 1){
            thisPixel = (i % int(pixelsPerFragment / updatedPixelsPerFragment) == newPixId);
        }

        if (thisPixel){
            
            // Compute offset to where sample_i for a pixel in the fragment starts. Base 
            // jump is 8 units (4 fragments * 2 units-per-step), but if every step
            // covers more than 1 pixel in the fragment, the jump is decreased.
            int sampleCorrect = 8 * sample_idx * int (pixelsPerFragment / updatedPixelsInFragBlock);

            // This is the comparison value to see if sample is masked or not
            int start_value_corrected = start_value + pixelCorrect + sampleCorrect;
            
            // Compute mask to discard samples
            if (sample_idx > 0){
                cov_mask = (1 << sample_idx) - 1;
            }
            
            // Apply test and mask samples if failed.
            if (a2c_x < start_value_corrected){
                sampleMask &= cov_mask;
                break;
            }
        }
    }
    
    // Modify sample mask
    gl_SampleMask[0] = sampleMask;
    
    // Draw the value of a2c_x on the triangle
    vec2 labelUV = (trianglePosition - vec2(-0.035, 0.04)) / vec2(0.07, 0.08);
    labelUV.y = 1.0 - labelUV.y;
    if (valueGlyph(labelUV, a2c_x)) {
        color = vec3(0.02);
    }

    outputColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
