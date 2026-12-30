"""Where eyes, nose, mouth and outline lie in a portrait, and what is hair, skin and cloth. Two models of MediaPipe find it: see README.md. They lie beside this file, or in the folder FACE_MODELS."""
import os, numpy as np
import mediapipe as mp
from mediapipe.tasks import python as T
from mediapipe.tasks.python import vision as V
H = os.environ.get('FACE_MODELS', os.path.dirname(os.path.abspath(__file__))); L = V.FaceLandmarker.create_from_options(V.FaceLandmarkerOptions(base_options=T.BaseOptions(model_asset_path=H + '/face_landmarker.task'), num_faces=1)); S = V.ImageSegmenter.create_from_options(V.ImageSegmenterOptions(base_options=T.BaseOptions(model_asset_path=H + '/selfie_multiclass_256x256.tflite'), output_confidence_masks=True))
def points(im): a = np.asarray(im.convert('RGB')); r = L.detect(mp.Image(image_format=mp.ImageFormat.SRGB, data=a)); return None if not r.face_landmarks else np.array([[p.x * a.shape[1], p.y * a.shape[0], p.z * a.shape[1]] for p in r.face_landmarks[0]])
def parts(im): a = np.asarray(im.convert('RGB')); r = S.segment(mp.Image(image_format=mp.ImageFormat.SRGB, data=a)); return [m.numpy_view().squeeze().copy() for m in r.confidence_masks]      # background, hair, body skin, face skin, clothes, others
