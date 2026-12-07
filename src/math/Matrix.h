#ifndef __GTA_MATRIX_H__
#define __GTA_MATRIX_H__

// SA eMatrixEulerFlags (Core/Matrix.h). The order bits select which of the
// three axes plays the role of each Euler index; SWAP_XZ and EULER_ANGLES pick
// the convention. Needed by CMatrix::ConvertToEulerAngles, which in turn is
// needed by CPed::ShoulderBoneRotation.
enum eMatrixEulerFlags : uint32 {
	SWAP_XZ = 0x01,

	TAIT_BRYAN_ANGLES = 0x0,
	EULER_ANGLES = 0x2,

	ORDER_XYZ = 0x00,
	ORDER_XZY = 0x04,
	ORDER_YZX = 0x08,
	ORDER_YXZ = 0x0C,
	ORDER_ZXY = 0x10,
	ORDER_ZYX = 0x14,

	// Special combined masks, do not use
	_ORDER_MASK = ORDER_XYZ | ORDER_XZY | ORDER_YZX | ORDER_YXZ | ORDER_ZXY | ORDER_ZYX,
	_ORDER_NEEDS_SWAP = 0x4
};

class CMatrix
{
public:
	union
	{
		float f[4][4];
		struct
		{
			float rx, ry, rz, rw;
			float fx, fy, fz, fw;
			float ux, uy, uz, uw;
			float px, py, pz, pw;
		};
	};

	RwMatrix *m_attachment;
	bool m_hasRwMatrix;	// are we the owner?


	CMatrix(void);
	CMatrix(CMatrix const &m);
	CMatrix(RwMatrix *matrix, bool owner = false);
	CMatrix(float scale){
		m_attachment = nil;
		m_hasRwMatrix = false;
		SetScale(scale);
	}
	~CMatrix(void);
	void Attach(RwMatrix *matrix, bool owner = false);
	void AttachRW(RwMatrix *matrix, bool owner = false);
	void Detach(void);
	void Update(void);
	void UpdateRW(void);
	// SA CMatrix::ConvertToEulerAngles / ConvertFromEulerAngles (Core/Matrix.cpp),
	// ported verbatim - index selection, the EPSILON guard on the gimbal case,
	// the SWAP_XZ and _ORDER_NEEDS_SWAP handling are all SA's.
	void ConvertToEulerAngles(float *pX, float *pY, float *pZ, uint32 uiFlags);
	void ConvertFromEulerAngles(float x, float y, float z, uint32 uiFlags);
	CMatrix &operator=(CMatrix const &rhs);
	CMatrix &operator+=(CMatrix const &rhs);
	CMatrix &operator*=(CMatrix const &rhs);

	CVector &GetPosition(void) { return *(CVector*)&px; }
	CVector &GetRight(void) { return *(CVector*)&rx; }
	CVector &GetForward(void) { return *(CVector*)&fx; }
	CVector &GetUp(void) { return *(CVector*)&ux; }

	const CVector &GetPosition(void) const { return *(CVector*)&px; }
	const CVector &GetRight(void) const { return *(CVector*)&rx; }
	const CVector &GetForward(void) const { return *(CVector*)&fx; }
	const CVector &GetUp(void) const { return *(CVector*)&ux; }


	void SetTranslate(float x, float y, float z);
	void SetTranslate(const CVector &trans){ SetTranslate(trans.x, trans.y, trans.z); }
	void Translate(float x, float y, float z){
		px += x;
		py += y;
		pz += z;
	}
	void Translate(const CVector &trans){ Translate(trans.x, trans.y, trans.z); }

	void SetScale(float s);
	void Scale(float scale)
	{
		for (int i = 0; i < 3; i++)
			for (int j = 0; j < 3; j++)
				f[i][j] *= scale;
	}
	void Scale(float sx, float sy, float sz)
	{
		for (int i = 0; i < 3; i++){
			f[i][0] *= sx;
			f[i][1] *= sy;
			f[i][2] *= sz;
		}
	}


	void SetRotateXOnly(float angle);
	void SetRotateYOnly(float angle);
	void SetRotateZOnly(float angle);
	void SetRotateX(float angle);
	void SetRotateY(float angle);
	void SetRotateZ(float angle);
	void SetRotate(float xAngle, float yAngle, float zAngle);
	// Replaces the rotation and leaves the translation alone. SetRotate zeroes
	// the position, so callers that want to keep it have to read the position
	// back first - which fails for a matrix that already carries a world
	// transform. SA has this as a separate routine (CDoor::UpdateFrameMatrix).
	void SetRotateKeepPos(float xAngle, float yAngle, float zAngle);
	void Rotate(float x, float y, float z);
	void RotateX(float x);
	void RotateY(float y);
	void RotateZ(float z);

	void Reorthogonalise(void);
	void CopyOnlyMatrix(const CMatrix &other);
	void SetUnity(void);
	void ResetOrientation(void);
	
	void CopyToRwMatrix(RwMatrix* matrix);
	
	void SetTranslateOnly(float x, float y, float z) {
		px = x;
		py = y;
		pz = z;
	}
	void SetTranslateOnly(const CVector& pos) {
		SetTranslateOnly(pos.x, pos.y, pos.z);
	}
	void CheckIntegrity(){}
};


CMatrix &Invert(const CMatrix &src, CMatrix &dst);
CMatrix Invert(const CMatrix &matrix);
CMatrix operator*(const CMatrix &m1, const CMatrix &m2);
inline CVector MultiplyInverse(const CMatrix &mat, const CVector &vec)
{
	CVector v(vec.x - mat.px, vec.y - mat.py, vec.z - mat.pz);
	float rx2 = mat.rx * mat.rx + mat.ry * mat.ry + mat.rz * mat.rz;
	float fx2 = mat.fx * mat.fx + mat.fy * mat.fy + mat.fz * mat.fz;
	float ux2 = mat.ux * mat.ux + mat.uy * mat.uy + mat.uz * mat.uz;
	float outX = mat.rx * v.x + mat.ry * v.y + mat.rz * v.z;
	float outY = mat.fx * v.x + mat.fy * v.y + mat.fz * v.z;
	float outZ = mat.ux * v.x + mat.uy * v.y + mat.uz * v.z;
	if(rx2 > 1.0e-12f && (rx2 - 1.0f > 1.0e-4f || 1.0f - rx2 > 1.0e-4f)) outX /= rx2;
	if(fx2 > 1.0e-12f && (fx2 - 1.0f > 1.0e-4f || 1.0f - fx2 > 1.0e-4f)) outY /= fx2;
	if(ux2 > 1.0e-12f && (ux2 - 1.0f > 1.0e-4f || 1.0f - ux2 > 1.0e-4f)) outZ /= ux2;
	return CVector(outX, outY, outZ);
}



class CCompressedMatrixNotAligned
{
	CVector m_vecPos;
	int8 m_rightX;
	int8 m_rightY;
	int8 m_rightZ;
	int8 m_upX;
	int8 m_upY;
	int8 m_upZ;
public:
	void CompressFromFullMatrix(CMatrix &other);
	void DecompressIntoFullMatrix(CMatrix &other);
};

class CCompressedMatrix : public CCompressedMatrixNotAligned
{
	int _alignment; // no clue what would this align to
};

#endif // __GTA_MATRIX_H__
