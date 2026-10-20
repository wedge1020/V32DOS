#pragma once
////////////////////////////////////////////////////////////////////////////////////////
//
// text.hpp - a small string builder
//
// A BIOS has no safe globals (see README), so the owner supplies the storage: a
// buffer of ints (a character is an int in Vircon32 C), usually a local array.
//
////////////////////////////////////////////////////////////////////////////////////////
class Text
{
    int  *buffer;
    int   length;

    public:
        void init (int *storage)
        {
            buffer    = storage;
            length    = 0;
            buffer[0] = 0;
        }

        int *text ()
        {
            return buffer;
        }

        int size ()
        {
            return length;
        }

        void add (int character)
        {
            buffer[length] = character;
            length         = length + 1;
            buffer[length] = 0;
        }

        void str (int *string)
        {
            while (*string)
            {
                add (*string);
                string     = string + 1;
            }
        }

        // spaces up to the given length (nothing when it is already longer)
        void pad (int to)
        {
            while (length < to)
            {
                add (' ');
            }
        }

        // the low `digits` hex digits of a value
        void hex (int value, int digits)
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
                add (nibble + 0x30);
                shift      = shift - 4;
            }
        }

        void hex32 (int value)
        {
            add ('0');
            add ('x');
            hex (value, 8);
        }

        // a signed decimal number
        void dec (int value)
        {
            int  digits[12];

            itoa (value, digits, 10);
            str  (digits);
        }

        // a decimal number, right aligned in `width` columns
        void decw (int value, int width)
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
                add (' ');
                count      = count + 1;
            }
            str (digits);
        }

        // a decimal number of at least two digits (zero padded)
        void dec2 (int value)
        {
            if (value < 10)
            {
                add ('0');
            }
            dec (value);
        }

        // a decimal number of at least four digits (zero padded)
        void dec4 (int value)
        {
            if (value < 1000)
            {
                add ('0');
            }
            if (value < 100)
            {
                add ('0');
            }
            if (value < 10)
            {
                add ('0');
            }
            dec (value);
        }
};
