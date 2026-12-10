/*
 * Copyright (C) HTC Corperation 2012
 *
 *
 * License terms:
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as published
 * by the Free Software Foundation.
 */
#ifndef IMC118_CODEC_H
#define IMC118_CODEC_H

struct imc118_codec_dai_data {
	struct mutex mutex;
	unsigned int rx_active;
	unsigned int tx_active;
	int input_select;
	int output_select;
};

struct imc118_codec{
	unsigned int session;
};

#endif /* IMC118_CODEC_H */
