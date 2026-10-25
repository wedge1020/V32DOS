#pragma once
////////////////////////////////////////////////////////////////////////////////////////
//
// text.h - a small string builder
//
// A BIOS has no safe globals (see README), so the owner supplies the storage: a
// buffer of ints (a character is an int in Vircon32 C), usually a local array.
//
////////////////////////////////////////////////////////////////////////////////////////
typedef struct Text
{
    int  *buffer;
    int   length;
}
Text;

void text_init (Text *self, int *storage)
{
    self->buffer    = storage;
    self->length    = 0;
    self->buffer[0] = 0;
}

int * text_text (Text *self)
{
    return self->buffer;
}

int text_size (Text *self)
{
    return self->length;
}

void text_add (Text *self, int character)
{
    self->buffer[self->length] = character;
    self->length         = self->length + 1;
    self->buffer[self->length] = 0;
}

void text_str (Text *self, int *string)
{
    while (*string)
    {
        text_add (self, *string);
        string     = string + 1;
    }
}

// spaces up to the given length (nothing when it is already longer)
void text_pad (Text *self, int to)
{
    while (self->length < to)
    {
        text_add (self, ' ');
    }
}

// the low `digits` hex digits of a value
void text_hex (Text *self, int value, int digits)
{
    int  shift     = (digits - 1) * 4;
    int  nibble    = 0;

    while (shift  >= 0)
    {
        nibble     = (value >> shift) & 15;
        if (nibble >  9)
        {
            nibble = nibble + 7;
}
        text_add (self, nibble + 0x30);
        shift      = shift - 4;
    }
}

void text_hex32 (Text *self, int value)
{
    text_add (self, '0');
    text_add (self, 'x');
    text_hex (self, value, 8);
}

// a signed decimal number
void text_dec (Text *self, int value)
{
    int  digits[12];

    itoa (value, digits, 10);
    text_str (self, digits);
}

// a decimal number, right aligned in `width` columns
void text_decw (Text *self, int value, int width)
{
    int  digits[12];
    int  count     = 0;

    itoa (value, digits, 10);
    while (digits[count])
    {
        count      = count + 1;
    }
    while (count   < width)
    {
        text_add (self, ' ');
        count      = count + 1;
    }
    text_str (self, digits);
}

// a decimal number of at least two digits (zero padded)
void text_dec2 (Text *self, int value)
{
    if (value < 10)
    {
        text_add (self, '0');
    }
    text_dec (self, value);
}

// a decimal number of at least four digits (zero padded)
void text_dec4 (Text *self, int value)
{
    if (value < 1000)
    {
        text_add (self, '0');
    }
    if (value < 100)
    {
        text_add (self, '0');
    }
    if (value < 10)
    {
        text_add (self, '0');
    }
    text_dec (self, value);
}

