# Fast training of small audio networks on one RTX 2060

**Takeaway**
1. The optimiser is worth about 1.1x to 1.4x, and weight averaging about 1.2x to 1.4x in steps. Neither is a 10x.
2. The larger gains should come from the pipeline (data made on the GPU) and from the design (DSP layers, symmetries, closed-form heads). This is an inference, not a measured result for our task.
3. MACs do not predict CPU time: DeepFilterNet2 cut real-time factor from 0.11 to 0.04 at about the same MACs.
4. Plain GRU on cuDNN is the safe recurrent default; minGRU's huge speed-ups were measured against plain-PyTorch GRU.
5. Faults are best removed by cheap gates before the long run: oracle ceiling, one-batch overfit, leakage audit, judge test.

Status: **verified** = the page or PDF was opened and read (HTML pages through a fetch tool that summarises them). **not re-checked** = search snippet or background knowledge; check before relying on it.

## 1. What shortens training

- Matrix optimisers (Muon, SOAP) against AdamW: about 1.4x speed-up at 0.1B parameters and 1.1x at 1.2B. These are language models, far larger than ours. A search summary of the same paper said 1.3x. https://arxiv.org/abs/2509.02046 (verified, abstract)
- AlgoPerf 2025: the external-tuning winner, Distributed Shampoo, was about 28% faster than the NAdamW baseline; the self-tuning winner, Schedule-Free AdamW, about 8%. https://arxiv.org/abs/2502.15015 (not re-checked)
- AlgoPerf follow-up: Schedule-Free AdamW v2 ranks first in self-tuning; Muon (PyTorch) is 6th, but climbs to 1st when targets are relaxed by 12%. SOAP was not evaluated. https://arxiv.org/html/2610.13036v1 (verified)
- Weight averaging on AlgoPerf: EMA and LAWA reach validation targets in about 82% of NAdamW's steps (about 1.2x); on a 124M language model about 2,200 steps against 3,200. Averaging does not replace learning-rate decay, and the benefit shrinks when the rate is annealed to zero. https://arxiv.org/html/2502.06761v3 (verified)
- Schedule-free AdamW removes the need to fix the run length in advance. https://arxiv.org/abs/2405.15682 (not re-checked)
- Post-hoc EMA picks the EMA length after the run from stored snapshots. https://arxiv.org/abs/2312.02696 (not re-checked)
- Model soups average fine-tuned runs at no inference cost. https://arxiv.org/abs/2203.05482 (not re-checked)
- muP lets hyperparameters tuned on a narrow model transfer to a wider one. At 30k to 2M parameters a full-size short sweep is probably simpler (my inference). https://arxiv.org/abs/2203.03466 (not re-checked)
- Schedule tricks on a small audio model (DeepFilterNet, 1.78M): warm-up plus per-iteration cosine, rising weight decay and batch size growing from 8 to 96 moved PESQ from 2.81 to 2.92. https://arxiv.org/abs/2205.05474 (verified)
- Extreme pipeline tuning: CIFAR-10 to 94% in seconds on one A100, with data handled on the GPU. It shows what the loader can cost on tiny models; the hardware and task differ. https://arxiv.org/abs/2404.00498 (not re-checked)

**For us (inference):** keep clean material in RAM or VRAM, do gain, noise, filtering, mixing and pitch synthesis as GPU tensor operations, and cache targets once. Start with AdamW or schedule-free AdamW; try Muon as one A/B arm, not as an article of faith. Keep an EMA always. Profile data time against step time before anything else. Distillation and closed-form initialisation: no measured speed-up was collected for this size.

## 2. Architectures per CPU operation

| Model | Params | Cost | Result | Status |
|---|---|---|---|---|
| RNNoise | 0.06M | 0.04 G MACs, RTF 0.03 | PESQ 2.33 | verified |
| DeepFilterNet | 1.78M | 0.35 G MACs, RTF 0.11 | PESQ 2.81 | verified |
| DeepFilterNet2 (simplified DNN) | 2.31M | 0.36 G MACs, RTF 0.04 | PESQ 3.08 | verified |
| LACE (scaled) | 900k | 280 MFLOPS | codec enhancement | verified |
| NoLACE | 1.8M | 620 MFLOPS | codec enhancement | verified |
| PESTO | 130k | under 10 ms forward | pitch | not re-checked |
| SwiftF0 | 95,842 | 132.6 ms per 5 s on CPU (RTF 0.027) | pitch | verified |

- DeepFilterNet rows: RTF on an i5-8250U notebook. The PESQ 3.08 row also includes a better loss and data. https://arxiv.org/abs/2205.05474 (verified)
- LACE and NoLACE: a small network computes filter coefficients every 5 ms, and classical differentiable DSP filters apply them. NoLACE was pre-trained 50 epochs (batch 256, 0.5 s sequences), then 50 adversarial; 165 hours of speech. https://arxiv.org/abs/2309.14521 (verified). The Opus 1.5 page quotes lower figures (100 and 400 MFLOPS, about 0.15% and 0.75% CPU): https://opus-codec.org/demo/opus-1.5/ (not re-checked)
- SwiftF0: STFT magnitude, only 132 bins (46.9 to 2094 Hz), five 5x5 convolutions, 200 log-spaced pitch bins, local expected value and a mass-based confidence. It reports harmonic mean 91.8 at 10 dB SNR against CREPE's 79.0. Praat (7.0 ms) is still much faster. https://arxiv.org/html/2508.18440 (verified)
- PESTO uses a transposition-equivariant objective. https://arxiv.org/abs/2508.01488 (not re-checked)
- minGRU: trains about 175x faster per step than GRU at length 512 and uses about 88% more memory. All models were in **plain PyTorch**, so this says nothing against the fused cuDNN GRU. minGRU also needs a hand-written parallel scan, and there was no audio test. https://arxiv.org/html/2410.01201v3 (verified)

**For us (inference):** default to causal convolutions over log-frequency (shared over pitch) followed by one small GRU. Try minGRU, LRU or a TCN only if a measured step time or CPU budget demands it. No like-for-like GRU against S4/LRU/TCN comparison at our size was found.

## 3. Physics and symmetry inside the network

- Pitch equivariance: convolve along a log-frequency axis; a shift of the input shifts the pitch posterior. SwiftF0 and PESTO above are small examples. Caution: formants and noise do not move with pitch, so keep an absolute-frequency branch (inference).
- Gain invariance: normalise level, pass the level as a separate feature, and predict ratios or log gains. Make it a unit test: scaling the input must leave pitch outputs unchanged (inference).
- Differentiable DSP lets the network drive known synthesis and filter blocks. https://arxiv.org/abs/2001.04643 (not re-checked); LACE/NoLACE above (verified).
- Closed-form heads: ridge regression as a differentiable last layer (R2-D2) https://arxiv.org/abs/1805.08136 (not re-checked); KalmanNet learns the Kalman gain inside a physical state model https://arxiv.org/abs/2107.10043 (not re-checked). A final ridge refit on frozen features is cheap to try.
- Uncertainty: heteroscedastic regression https://arxiv.org/abs/1703.04977 (not re-checked). Plain Gaussian likelihood can train badly; beta-NLL addresses this https://arxiv.org/abs/2203.09168 (not re-checked). For pitch, a posterior over bins already gives a confidence.
- **Fallback rule (inference):** calibrate confidence on held-out real audio, then blend to the DSP-only estimate below a threshold. Test calibration; do not assume it.

## 4. Finding faults before the long run

Published checklists: Karpathy's recipe (inspect data, fix seeds, check loss at initialisation, overfit one batch, then add complexity) http://karpathy.github.io/2019/04/25/recipe/ (not re-checked); Google's Deep Learning Tuning Playbook https://developers.google.com/machine-learning/guides/deep-learning-tuning-playbook (not re-checked); leakage taxonomy by Kapoor and Narayanan https://arxiv.org/abs/2207.07048 (not re-checked); learning-curve extrapolation with LC-PFN https://arxiv.org/abs/2310.20447 (not re-checked). SwiftF0 grouped its folds by speaker, instrument or piece to stop leakage (verified, URL above).

Proposed gates, all inference, in order:
1. Oracle ceiling: feed true parameters to the DSP. If the judge barely improves, no network will.
2. Label check: listen to and plot random samples exactly as they reach the loss.
3. Loss at initialisation and after closed-form initialisation matches the expected value.
4. Overfit one batch to near zero; then learn 100 clips by heart.
5. Streaming equals offline, sample for sample; perturbing the future changes nothing.
6. Split by speaker and source; hash for duplicates.
7. Judge test: identity, silence, the DSP baseline, the oracle and a deliberately damaged output must rank correctly.
8. Synthetic-to-real gap: a small locked real set scored from the first pilot, and listening.
9. Pilot learning curves for several seeds or data amounts; stop if the extrapolation misses the target.
10. Export parity (PyTorch against C++) on an untrained model, plus a CPU timing, before training.

## 5. CPU inference and quantisation

- RTNeural is built for real-time inference with compile-time model sizes. https://arxiv.org/abs/2106.03037 (not re-checked). A DAFx 2026 paper reports 0.43 microseconds per sample for it on neural audio effects, and an earlier Android study found it consistently faster than ONNX Runtime through lower call overhead: https://dafx26.mit.edu/assets/papers/DAFx26_paper_18.pdf (not re-checked)
- int8: an int8 streaming enhancement runtime reports 3.3x over fp32 ONNX Runtime on an Apple M2 (runtime and precision both differ) https://arxiv.org/pdf/2607.25350 (not re-checked). On a RISC-V microcontroller, uniform int8 cost 0.3 PESQ and mixed FP16/INT8 only 0.06 https://arxiv.org/abs/2210.07692 (not re-checked). Neither is x86.
- Recommendation (inference): ship float32 first with hand-written SIMD kernels, flush denormals, no runtime threads. A 2M-parameter dense recurrent net run once per frame at 400 fps is about 0.8 G MACs/s, which is heavy; aim lower or run the large part at 100 fps. Add int8 only if measured, with quantisation-aware testing.
- Determinism: fix the instruction path, summation order and library version, and compare outputs across block sizes. Bit-identity across different SIMD paths should not be assumed. No source was collected on this.

## Gaps
Not found or not searched: measured speed-ups for distillation, progressive resizing, closed-form initialisation and fp16 on Turing; AVX2 int8 figures for small GRUs; determinism.
